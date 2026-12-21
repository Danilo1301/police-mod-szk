#include "../pch.h"
#include "MenuCompat.h"

#include <dlfcn.h>
#include <memory>
#include <unordered_map>

// ---------------------------------------------------------------------------
// Header da API NOVA do menu. Os nomes que colidem com a API antiga (que o resto do
// codigo usa) sao renomeados com prefixo M64_ so dentro deste arquivo. Isso nao muda
// nada em runtime: so a ordem dos metodos virtuais importa para chamar o menu real.
// ---------------------------------------------------------------------------
#define IEventListener M64_IEventListener
#define HorizontalAlign M64_HorizontalAlign
#define VerticalAlign M64_VerticalAlign
#define IContainer M64_IContainer
#define IWindow M64_IWindow
#define IWidget M64_IWidget
#define IAudio M64_IAudio
#define IMenuSZK M64_IMenuSZK
// enumeradores globais do header novo colidem com os do aml-psdk (eFontAlignment/eFontStyle)
#define ALIGN_CENTER M64_ALIGN_CENTER
#define ALIGN_LEFT M64_ALIGN_LEFT
#define ALIGN_RIGHT M64_ALIGN_RIGHT
#define FONT_GOTHIC M64_FONT_GOTHIC
#define FONT_SUBTITLES M64_FONT_SUBTITLES
#define FONT_MENU M64_FONT_MENU
#define FONT_PRICEDOWN M64_FONT_PRICEDOWN
#include "menuSZK64/imenuSZK.h"
#undef IEventListener
#undef HorizontalAlign
#undef VerticalAlign
#undef IContainer
#undef IWindow
#undef IWidget
#undef IAudio
#undef IMenuSZK
#undef ALIGN_CENTER
#undef ALIGN_LEFT
#undef ALIGN_RIGHT
#undef FONT_GOTHIC
#undef FONT_SUBTITLES
#undef FONT_MENU
#undef FONT_PRICEDOWN

namespace
{
M64_IMenuSZK* m64 = nullptr;

std::string Px(float v)
{
    return std::to_string((int)std::round(v)) + "px";
}
std::string Pct(float v)
{
    return std::to_string(v) + "%";
}

template <typename... A> struct CompatEvent : public IEventListener<A...>
{
    using Callback = typename IEventListener<A...>::Callback;
    std::vector<Callback> cbs;
    void Add(const Callback& cb) override
    {
        cbs.push_back(cb);
    }
    void Emit(A... args) override
    {
        auto copy = cbs; // callbacks podem registrar outros callbacks
        for (auto& c : copy) c(args...);
    }
};

M64_HorizontalAlign ToNew(HorizontalAlign a)
{
    switch (a)
    {
        case HorizontalAlign::Middle: return M64_HorizontalAlign::Middle;
        case HorizontalAlign::Right: return M64_HorizontalAlign::Right;
        default: return M64_HorizontalAlign::Left;
    }
}
M64_VerticalAlign ToNew(VerticalAlign a)
{
    switch (a)
    {
        case VerticalAlign::Middle: return M64_VerticalAlign::Middle;
        case VerticalAlign::Bottom: return M64_VerticalAlign::Bottom;
        default: return M64_VerticalAlign::Top;
    }
}
GameFontAlignment ToNew(eFontAlignment a)
{
    switch (a)
    {
        case ALIGN_RIGHT: return GameFontAlignment::M64_ALIGN_RIGHT;
        case ALIGN_CENTER: return GameFontAlignment::M64_ALIGN_CENTER;
        default: return GameFontAlignment::M64_ALIGN_LEFT;
    }
}
GameFontStyle ToNew(eFontStyle s)
{
    switch (s)
    {
        case FONT_GOTHIC: return GameFontStyle::M64_FONT_GOTHIC;
        case FONT_MENU: return GameFontStyle::M64_FONT_MENU;
        case FONT_PRICEDOWN: return GameFontStyle::M64_FONT_PRICEDOWN;
        default: return GameFontStyle::M64_FONT_SUBTITLES;
    }
}

// textura (void* na API antiga) -> ITexture* da API nova (+ caminho, para usar como background)
std::unordered_map<void*, std::string> g_texturePaths;

// ---------------------------------------------------------------------------
// Container
// ---------------------------------------------------------------------------
class CompatContainer;
std::vector<CompatContainer*> g_containers; // todos os containers anexados (sincronizados por frame)

class CompatContainer : public IContainer
{
public:
    M64_IContainer* nc = nullptr; // container real (nullptr enquanto nao anexado)
    bool ownsNc = true;           // false para o main container e containers de itens de janela
    std::string bgPath;

    struct Snap
    {
        CVector2D off, sz;
        int ha, va, ct;
        bool fillH, fillV, drawBg, vis, drag, hidePause;
        float fillPct, fontSize, marginLeft;
        CRGBA bg, hl, fontColor;
        int fAlign, fStyle, tha, tva;
        std::string text, bgPath;
        bool operator==(const Snap& o) const
        {
            return off.x == o.off.x && off.y == o.off.y && sz.x == o.sz.x && sz.y == o.sz.y && ha == o.ha && va == o.va && ct == o.ct &&
                fillH == o.fillH && fillV == o.fillV && drawBg == o.drawBg && vis == o.vis && drag == o.drag && hidePause == o.hidePause &&
                fillPct == o.fillPct && fontSize == o.fontSize && marginLeft == o.marginLeft && bg.r == o.bg.r && bg.g == o.bg.g &&
                bg.b == o.bg.b && bg.a == o.bg.a && hl.r == o.hl.r && hl.g == o.hl.g && hl.b == o.hl.b && hl.a == o.hl.a &&
                fontColor.r == o.fontColor.r && fontColor.g == o.fontColor.g && fontColor.b == o.fontColor.b &&
                fontColor.a == o.fontColor.a && fAlign == o.fAlign && fStyle == o.fStyle && tha == o.tha && tva == o.tva &&
                text == o.text && bgPath == o.bgPath;
        }
    };
    Snap last;
    bool hasLast = false;

    explicit CompatContainer(const std::string& t)
    {
        tag = t;
        onClick = new CompatEvent<>();
        onBeforeDraw = new CompatEvent<>();
        onAfterDraw = new CompatEvent<>();
    }

    ~CompatContainer() override
    {
        Detach();
        delete (CompatEvent<>*)onClick;
        delete (CompatEvent<>*)onBeforeDraw;
        delete (CompatEvent<>*)onAfterDraw;
    }

    // Usa um container que ja existe no menu (main container / item de janela)
    void Adopt(M64_IContainer* existing)
    {
        nc = existing;
        ownsNc = false;
        Bind();
        g_containers.push_back(this);
        hasLast = false;
        for (auto* c : children) static_cast<CompatContainer*>(c)->Attach(nc);
    }

    void Bind()
    {
        nc->onClick->AddRef(this, [this]() { onClick->Emit(); });
        nc->onPreUpdateTransform->AddRef(this, [this]() { onBeforeDraw->Emit(); });
        nc->onPostUpdateTransform->AddRef(this, [this]() { onAfterDraw->Emit(); });
    }

    void Attach(M64_IContainer* parentNc)
    {
        if (nc) return;
        nc = parentNc->AddChild_I(tag);
        ownsNc = true;
        Bind();
        g_containers.push_back(this);
        hasLast = false;
        Sync();
        for (auto* c : children) static_cast<CompatContainer*>(c)->Attach(nc);
    }

    void DropNcRecursive()
    {
        for (auto* c : children) static_cast<CompatContainer*>(c)->DropNcRecursive();
        if (!nc) return;
        g_containers.erase(std::remove(g_containers.begin(), g_containers.end(), this), g_containers.end());
        nc = nullptr;
    }

    void Detach()
    {
        if (!nc) return;
        M64_IContainer* old = nc;
        old->onClick->Remove(this);
        old->onPreUpdateTransform->Remove(this);
        old->onPostUpdateTransform->Remove(this);
        bool destroy = ownsNc;
        DropNcRecursive();
        if (destroy) old->Destroy(); // o menu destroi tambem os filhos
    }

    IContainer* AddChild(IContainer* child) override
    {
        auto* c = static_cast<CompatContainer*>(child);
        if (c->parent && c->parent != this) static_cast<CompatContainer*>(c->parent)->RemoveChild(c, false);
        if (c->parent == this) return child;
        c->parent = this;
        children.push_back(c);
        if (nc) c->Attach(nc);
        return child;
    }

    void RemoveChild(IContainer* child, bool destroy = false) override
    {
        auto* c = static_cast<CompatContainer*>(child);
        children.erase(std::remove(children.begin(), children.end(), child), children.end());
        c->parent = nullptr;
        c->Detach();
        if (destroy) delete c;
    }

    void SetBackgroundImage(std::string src) override
    {
        bgPath = src;
    }
    void SetBackgroundImage(void* texture) override
    {
        auto it = g_texturePaths.find(texture);
        bgPath = (it != g_texturePaths.end()) ? it->second : std::string();
    }

    void Sync()
    {
        if (!nc) return;

        Snap s;
        s.off = localOffset;
        s.sz = size;
        s.ha = (int)horizontalAlign;
        s.va = (int)verticalAlign;
        s.ct = (int)clickThroughMode;
        s.fillH = fillHorizontal;
        s.fillV = fillVertical;
        s.drawBg = drawBackground;
        s.vis = isVisible;
        s.drag = canBeDragged;
        s.hidePause = hideWhenPauseGame;
        s.fillPct = fillHorizontalPercentage;
        s.fontSize = textFont.fontSize;
        s.marginLeft = textMarginLeft;
        s.bg = backgroundColor;
        s.hl = highlightColor;
        s.fontColor = textFont.color;
        s.fAlign = (int)textFont.align;
        s.fStyle = (int)textFont.style;
        s.tha = (int)textHorizontalAlign;
        s.tva = (int)textVerticalAlign;
        s.text = text;
        s.bgPath = bgPath;
        if (hasLast && s == last) return;
        last = s;
        hasLast = true;

        // main container (raiz) nao recebe layout: so os filhos
        if (!ownsNc && parent == nullptr && tag == "root") return;

        auto& st = nc->style;
        st.position = "absolute";

        // ---- largura / posicao X
        if (fillHorizontal)
            st.width = Pct(fillHorizontalPercentage * 100.0f);
        else
            st.width = Px(size.x);
        st.margin.left = 0;
        switch (horizontalAlign)
        {
            case HorizontalAlign::Right:
                st.left = "auto";
                st.right = Px(-localOffset.x);
                break;
            case HorizontalAlign::Middle:
                st.right = "auto";
                if (fillHorizontal)
                    st.left = Pct((100.0f - fillHorizontalPercentage * 100.0f) / 2.0f);
                else
                {
                    st.left = "50%";
                    st.margin.left = -size.x / 2.0f + localOffset.x;
                }
                break;
            default:
                st.right = "auto";
                st.left = Px(localOffset.x);
                break;
        }

        // ---- altura / posicao Y
        st.height = Px(size.y);
        st.margin.top = 0;
        if (fillVertical) st.height = "100%";
        switch (verticalAlign)
        {
            case VerticalAlign::Bottom:
                st.top = "auto";
                st.bottom = Px(-localOffset.y);
                break;
            case VerticalAlign::Middle:
                st.bottom = "auto";
                if (fillVertical)
                    st.top = "0px";
                else
                {
                    st.top = "50%";
                    st.margin.top = -size.y / 2.0f + localOffset.y;
                }
                break;
            default:
                st.bottom = "auto";
                st.top = Px(localOffset.y);
                break;
        }

        // ---- aparencia
        CRGBA bg = backgroundColor;
        if (!drawBackground) bg.a = 0;
        st.backgroundColor = bg;
        st.backgroundColorClicked = highlightColor;
        st.backgroundImage = bgPath;

        // ---- texto
        nc->text = text;
        nc->fontStyle.size = textFont.fontSize;
        nc->fontStyle.color = textFont.color;
        nc->fontStyle.align = ToNew(textFont.align);
        nc->fontStyle.style = ToNew(textFont.style);
        st.textHorizontalAlign = ToNew(textHorizontalAlign);
        st.textVerticalAlign = ToNew(textVerticalAlign);
        st.textOffset.x = textMarginLeft;

        // ---- comportamento
        nc->visible = isVisible;
        nc->canDrag = canBeDragged;
        nc->hideWhenPaused = hideWhenPauseGame;
        bool through = (clickThroughMode != ClickThroughMode::CantClickThrough);
        nc->canClickThrough = through;
        nc->canBlockTouchEvents = !through;
    }
};

CompatContainer* g_root = nullptr;

// ---------------------------------------------------------------------------
// Janela e itens
// Os itens sao criados no menu real so na primeira atualizacao depois da criacao da janela,
// porque na API antiga propriedades como addBy/subTitle sao definidas DEPOIS de criar o item,
// e na API nova elas fazem parte da criacao.
// ---------------------------------------------------------------------------
class CompatItemBase
{
public:
    IMenuItem* ni = nullptr;
    virtual ~CompatItemBase() = default;
    virtual void Materialize(M64_IWindow* w) = 0;
};

class CompatWindowItem : public IWindowItem, public CompatItemBase
{
public:
    std::string text;
    bool custom = false;
    CompatContainer* adopted = nullptr;

    CompatWindowItem(const std::string& t, bool isCustom, float h) : text(t), custom(isCustom)
    {
        height = h;
        container = new CompatContainer("windowItem");
        titleContainer = new CompatContainer("windowItemTitle");
    }
    void SetTitle(std::string title) override
    {
        text = title;
        if (ni) ni->GetContainer()->text = title;
    }
    void Materialize(M64_IWindow* w) override
    {
        ni = custom ? w->AddCustomItem(text, height) : w->AddItem(text);
        if (ni) static_cast<CompatContainer*>(container)->Adopt(ni->GetContainer());
    }
};

class CompatButton : public IWindowItemButton, public CompatItemBase
{
public:
    std::string text;
    explicit CompatButton(const std::string& t) : text(t)
    {
        onClick = new CompatEvent<>();
    }
    void Materialize(M64_IWindow* w) override
    {
        ni = w->AddButton(text, [this]() { onClick->Emit(); });
    }
};

class CompatOptions : public IWindowItemOptions, public CompatItemBase
{
public:
    enum Kind
    {
        Plain,
        IntRange,
        FloatRange
    } kind = Plain;
    std::string text;
    int* pInt = nullptr;
    float* pFloat = nullptr;
    int minI = 0, maxI = 0;
    std::vector<std::pair<std::string, int>> pendingOptions;
    int pendingIndex = -1;

    CompatOptions(Kind k, const std::string& t) : kind(k), text(t)
    {
        onOptionChange = new CompatEvent<>();
        addBy = 1.0f;
    }
    void AddOption(std::string optionText, int value) override
    {
        if (ni)
            ni->AddOption(value, optionText);
        else
            pendingOptions.emplace_back(optionText, value);
    }
    int GetCurrentOptionValue() override
    {
        if (ni) return ni->GetCurrentOptionValue();
        if (kind == IntRange && pInt) return *pInt;
        return 0;
    }
    void SetOptionIndex(int index) override
    {
        if (ni)
            ni->SetOptionIndex(index);
        else
            pendingIndex = index;
    }
    void Materialize(M64_IWindow* w) override
    {
        switch (kind)
        {
            case IntRange: ni = w->AddIntOptions(text, pInt, minI, maxI, std::max(1, (int)std::lround(addBy))); break;
            case FloatRange: ni = w->AddFloatOptions(text, pFloat, -100000.0f, 100000.0f, addBy); break;
            default: ni = w->AddOptions(text); break;
        }
        if (!ni) return;
        for (auto& o : pendingOptions) ni->AddOption(o.second, o.first);
        pendingOptions.clear();
        if (pendingIndex >= 0) ni->SetOptionIndex(pendingIndex);
        ni->onValueChange->AddRef(this, [this]() { onOptionChange->Emit(); });
    }
};

class CompatCheckbox : public IWindowItem, public CompatItemBase
{
public:
    std::string text;
    bool* p;
    CompatCheckbox(const std::string& t, bool* b) : text(t), p(b)
    {
    }
    void SetTitle(std::string t) override
    {
        text = t;
    }
    void Materialize(M64_IWindow* w) override
    {
        ni = w->AddCheckbox(text, p);
    }
};

std::vector<class CompatWindow*> g_windows;

class CompatWindow : public IWindow
{
public:
    float x, y, width;
    M64_IWindow* nw = nullptr;
    bool closedBeforeCreate = false;
    std::vector<std::unique_ptr<CompatItemBase>> items;

    CompatWindow(float x_, float y_, float w_, const std::string& t) : x(x_), y(y_), width(w_)
    {
        title = t;
    }

    ~CompatWindow() override
    {
        g_windows.erase(std::remove(g_windows.begin(), g_windows.end(), this), g_windows.end());
    }

    void Materialize()
    {
        if (nw || closedBeforeCreate) return;
        nw = m64->CreateWindow(x, y, width, title, subTitle);
        if (!nw) return;
        nw->onClose->AddRef(this,
            [this]()
            {
                nw = nullptr;
                closedBeforeCreate = true;
            });
        for (auto& it : items) it->Materialize(nw);
    }

    template <typename T> T* Push(T* item)
    {
        items.emplace_back(static_cast<CompatItemBase*>(item));
        if (nw) item->Materialize(nw); // janela ja aberta: cria na hora
        return item;
    }

    IWindowItem* AddText(std::string text) override
    {
        return Push(new CompatWindowItem(text, false, 0));
    }
    IWindowItem* AddCheckbox(std::string text, bool* pBool) override
    {
        return Push(new CompatCheckbox(text, pBool));
    }
    IWindowItemButton* AddButton(std::string text) override
    {
        return Push(new CompatButton(text));
    }
    IWindowItemOptions* AddOptions(std::string text) override
    {
        return Push(new CompatOptions(CompatOptions::Plain, text));
    }
    IWindowItemOptions* AddFloatRange(std::string text, float* pFloat) override
    {
        auto* o = new CompatOptions(CompatOptions::FloatRange, text);
        o->pFloat = pFloat;
        return Push(o);
    }
    IWindowItemOptions* AddIntRange(std::string text, int* pInt, int min, int max) override
    {
        auto* o = new CompatOptions(CompatOptions::IntRange, text);
        o->pInt = pInt;
        o->minI = min;
        o->maxI = max;
        return Push(o);
    }
    IWindowItem* AddCustomItem(std::string text, float height) override
    {
        return Push(new CompatWindowItem(text, true, height));
    }

    void Close() override
    {
        closedBeforeCreate = true;
        if (nw)
        {
            M64_IWindow* w = nw;
            nw = nullptr;
            w->Close();
        }
    }
};

// ---------------------------------------------------------------------------
// Widget / Audio
// ---------------------------------------------------------------------------
std::vector<class CompatWidget*> g_widgets;

class CompatWidget : public IWidget
{
public:
    M64_IWidget* nw;
    bool lastVisible = true;
    explicit CompatWidget(M64_IWidget* w) : nw(w)
    {
        onClick = new CompatEvent<>();
        nw->onClick->AddRef(this, [this]() { onClick->Emit(); });
        g_widgets.push_back(this);
    }
    ~CompatWidget() override
    {
        g_widgets.erase(std::remove(g_widgets.begin(), g_widgets.end(), this), g_widgets.end());
        if (nw)
        {
            nw->onClick->Remove(this);
            nw->Destroy();
        }
        delete (CompatEvent<>*)onClick;
    }
    void SetPosition(float x, float y) override
    {
        nw->SetPosition(x, y);
    }
    CVector2D GetSize() override
    {
        float s = nw->GetSize();
        return CVector2D(s, s);
    }
    void Close() override
    {
        if (nw)
        {
            nw->onClick->Remove(this);
            nw->Destroy();
            nw = nullptr;
        }
        // sai da lista que o Sync percorre todo frame (antes widgets fechados ficavam la pra sempre)
        g_widgets.erase(std::remove(g_widgets.begin(), g_widgets.end(), this), g_widgets.end());
    }
    void SetSizeCompat(float s)
    {
        if (nw) nw->SetSize(s);
    }
    void Sync()
    {
        if (nw && lastVisible != visible)
        {
            lastVisible = visible;
            nw->SetVisible(visible);
        }
    }
};

static void CompatSetWidgetSizeImpl(IWidget* widget, float size)
{
    // todo IWidget criado neste build 64 bits e um CompatWidget
    if (widget) static_cast<CompatWidget*>(widget)->SetSizeCompat(size);
}

class CompatAudio : public IAudio
{
public:
    M64_IAudio* a;
    explicit CompatAudio(M64_IAudio* x) : a(x)
    {
    }
    void Play() override
    {
        if (a) a->Play();
    }
    void Stop() override
    {
        if (a) a->Stop();
    }
    void SetLoop(bool loop) override
    {
        if (a) a->SetLoop(loop);
    }
    bool Finished() override
    {
        return a ? a->Finished() : true;
    }
    bool Loaded() override
    {
        return a ? a->Loaded() : false;
    }
    bool Is3D() override
    {
        return a ? a->Is3D() : false;
    }
    void AttachToCPlaceable(void* ptr) override
    {
        if (a) a->AttachToCPlaceable((CPlaceable*)ptr);
    }
    void SetVolume(float v) override
    {
        if (a) a->SetVolume(v);
    }
};

class CompatDebug : public IDebug
{
public:
    void AddLine(std::string text) override
    {
        m64->AddLogMessage(text);
    }
    void AddLine(std::string text, CRGBA) override
    {
        m64->AddLogMessage(text);
    }
    void Clear() override
    {
    }
};

// ---------------------------------------------------------------------------
// IMenuSZK (API antiga)
// ---------------------------------------------------------------------------
void* (*pGetPed)(int) = nullptr;
void* (*pGetVehicle)(int) = nullptr;

class CompatMenu : public IMenuSZK_v1
{
public:
    bool firstUpdateDone = false;

    template <typename T> static T* Ev()
    {
        return new CompatEvent<>();
    }

    void Init()
    {
        fileLog->Log("[MenuCompat] Init: criando eventos");
        debug = new CompatDebug();
        onGameFirstUpdate = new CompatEvent<>();
        onGamePlayerReady = new CompatEvent<>();
        onBeforeMenuUpdate = new CompatEvent<>();
        onAfterMenuUpdate = new CompatEvent<>();
        onGameUpdate = new CompatEvent<>();
        onDrawBeforeMenu = new CompatEvent<>();
        onDrawAfterMenu = new CompatEvent<>();
        onPostDrawRadar = new CompatEvent<>();
        onPedAdded = new CompatEvent<int>();
        onPedRemoved = new CompatEvent<int>();
        onVehicleAdded = new CompatEvent<int>();
        onVehicleRemoved = new CompatEvent<int>();

        fileLog->Log("[MenuCompat] Init: procurando CPools");
        void* h = aml->GetLibHandle("libGTASA.so");
        pGetPed = (void* (*)(int))aml->GetSym(h, "_ZN6CPools6GetPedEi");
        pGetVehicle = (void* (*)(int))aml->GetSym(h, "_ZN6CPools10GetVehicleEi");

        fileLog->Log("[MenuCompat] Init: container raiz");
        g_root = new CompatContainer("root");
        g_root->Adopt(m64->GetMainContainer());

        fileLog->Log("[MenuCompat] Init: registrando eventos do menu real");
        // ---- eventos do menu real -> eventos antigos
        m64->onPlayerReady->Add([this]() { onGamePlayerReady->Emit(); });

        m64->onMenuProcess->Add(
            [this](unsigned int dt)
            {
                deltaTime = (int)dt;
                onBeforeMenuUpdate->Emit();
                for (auto* w : std::vector<CompatWindow*>(g_windows)) w->Materialize();
                for (auto* c : std::vector<CompatContainer*>(g_containers)) c->Sync();
                for (auto* w : g_widgets) w->Sync();
                onAfterMenuUpdate->Emit();
            });

        m64->onScriptProcess->Add(
            [this](unsigned int dt)
            {
                deltaTime = (int)dt;
                if (!firstUpdateDone)
                {
                    firstUpdateDone = true;
                    onGameFirstUpdate->Emit();
                }
                onGameUpdate->Emit();
            });

        m64->onDrawBeforeMenu->Add([this](unsigned int) { onDrawBeforeMenu->Emit(); });
        m64->onDrawAfterMenu->Add([this](unsigned int) { onDrawAfterMenu->Emit(); });
        m64->onPostDrawRadar->Add([this]() { onPostDrawRadar->Emit(); });

        m64->onPedAdded->Add([this](GameEntity e) { onPedAdded->Emit(e.ref); });
        m64->onPedRemoved->Add([this](GameEntity e) { onPedRemoved->Emit(e.ref); });
        m64->onVehicleAdded->Add([this](GameEntity e) { onVehicleAdded->Emit(e.ref); });
        m64->onVehicleRemoved->Add([this](GameEntity e) { onVehicleRemoved->Emit(e.ref); });
    }

    IWindow* CreateWindow(float x, float y, float width, std::string title) override
    {
        auto* w = new CompatWindow(x, y, width, title);
        g_windows.push_back(w);
        return w;
    }

    IWidget* CreateWidget(float x, float y, float size, std::string bgImage, std::string image) override
    {
        auto* nw = m64->CreateWidget(x, y, size, bgImage, image);
        return nw ? new CompatWidget(nw) : nullptr;
    }

    IContainer* CreateContainer(std::string tag) override
    {
        return new CompatContainer(tag);
    }
    IContainer* GetRootContainer() override
    {
        return g_root;
    }

    void SetGlobalIntVariable(const std::string& key, int value) override
    {
        m_globals[key] = value;
    }
    int GetGlobalIntVariable(const std::string& key) override
    {
        auto it = m_globals.find(key);
        return it == m_globals.end() ? 0 : it->second;
    }

    void* GetCPedFromRef(int ref) override
    {
        return pGetPed ? pGetPed(ref) : nullptr;
    }
    void* GetCVehicleFromRef(int ref) override
    {
        return pGetVehicle ? pGetVehicle(ref) : nullptr;
    }

    void* LoadTexture(std::string src) override
    {
        ITexture* t = m64->GetOrLoadTexture(src);
        if (t) g_texturePaths[(void*)t] = src;
        return (void*)t;
    }

    // O menuSZK_v2 nao oferece criacao de textura vazia. Nada no mod usa isto hoje.
    void* CreateEmptyRwTexture(int width, int height, const std::string& textureName) override
    {
        fileLog->Error("CreateEmptyRwTexture nao suportado em 64 bits: " + textureName);
        return nullptr;
    }

    void DrawTextureOnRadar(void* texture, CVector worldPosition, CRGBA color, float size) override
    {
        if (!texture) return;
        CVector2D radarPos;
        CRadar::TransformRealWorldPointToRadarSpace(radarPos, CVector(worldPosition.x, worldPosition.y, 0.0f));
        m64->DrawTextureOnRadar((ITexture*)texture, radarPos, color, CVector2D(size, size));
    }

    void DrawTextureOnWorld(void* texture, CVector worldPosition, CRGBA color, CVector2D size) override
    {
        if (!texture) return;

        // Igual a referencia (utils.h DrawTextureOnWorld): so desenha ate 20m,
        // diminui com a distancia (minimo 35%) e some suavemente nos ultimos 5m.
        constexpr float drawDistance = 20.0f;
        constexpr float fadeDistance = 5.0f;
        constexpr float minScale = 0.35f;

        if (g_playerPosition)
        {
            float distance = (float)distanceBetweenPoints(*g_playerPosition, worldPosition);
            if (distance > drawDistance) return;

            float scale = 1.0f - ((distance / drawDistance) * (1.0f - minScale));
            size.x *= scale;
            size.y *= scale;

            if (distance > drawDistance - fadeDistance)
            {
                float fade = (drawDistance - distance) / fadeDistance;
                color.a = (unsigned char)(color.a * fade);
            }
        }

        CVector2D screen = m64->ConvertWorldToScreenCoords(worldPosition, true);
        screen.x -= size.x / 2;
        screen.y -= size.y / 2;
        m64->DrawTexture((ITexture*)texture, screen, size, color);
    }

    CVector2D ConvertWorldPositionToScreenPosition(CVector worldPosition) override
    {
        return m64->ConvertWorldToScreenCoords(worldPosition, true);
    }

    std::string GetLocalizationsPath() override
    {
        return std::string(aml->GetAndroidDataRootPath()) + "/mods/data/localization";
    }
    // O menuSZK_v2 nao tem registro de pasta; o texto vem do GetLocalizationText dele.
    void RegisterLocalizationFolder(std::string) override
    {
    }
    std::string GetLocalizationText(std::string key) override
    {
        return m64->GetLocalizationText(key);
    }

    IAudio* LoadAudio(std::string src) override
    {
        return new CompatAudio(m64->GetOrLoadAudio(src));
    }
    IAudio* Load3DAudio(std::string src) override
    {
        return new CompatAudio(m64->GetOrLoad3DAudio(src));
    }
    void UnloadAudio(IAudio* audio) override
    {
        delete audio;
    } // o audio real e compartilhado/cacheado pelo menu

private:
    std::unordered_map<std::string, int> m_globals;
};

CompatMenu g_menu;
} // namespace

// Fora do namespace anonimo para ter linkage externo (declarada em MenuCompat.h)
void MenuCompat_SetWidgetSize(IWidget* widget, float size)
{
    CompatSetWidgetSizeImpl(widget, size);
}

// ---- V131: teclado da tela ----
namespace
{
std::function<void(const std::string&)> g_kbCb;
bool g_kbHooked = false;
} // namespace

bool MenuCompat_OpenKeyboard(const std::string& initial, std::function<void(const std::string&)> cb)
{
    if (!m64 || !m64->onKeyboardResult) return false;
    if (!g_kbHooked)
    {
        g_kbHooked = true;
        // o evento e do menu (outros mods tambem recebem); so entregamos se fomos nos que abrimos o teclado
        m64->onKeyboardResult->Add(
            [](std::string result)
            {
                auto done = g_kbCb;
                g_kbCb = nullptr;
                if (done) done(result);
            });
    }
    g_kbCb = std::move(cb);
    m64->ToggleKeyboard(initial, KeyboardFlags::None);
    return true;
}

void IMenuSZK_v1::LogOnScreen(const std::string& line, ScreenLogType type, int displayTime)
{
    if (m64) m64->LogOnScreen(line, type, displayTime);
}

bool MenuCompat_Init()
{
    m64 = (M64_IMenuSZK*)GetInterface("menuSZK_v2");
    if (!m64) return false;
    fileLog->Log("[MenuCompat] interface menuSZK_v2 encontrada");
    g_menu.Init();
    fileLog->Log("[MenuCompat] Init concluido");
    menuSZK = &g_menu;

    return true;
}
