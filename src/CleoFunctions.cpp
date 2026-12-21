#include "CleoFunctions.h"
#include <algorithm>

std::vector<WaitFunction*> waitFunctions;

static bool WaitFnAlive(WaitFunction* wf)
{
    return std::find(waitFunctions.begin(), waitFunctions.end(), wf) != waitFunctions.end();
}

void CleoFunctions::Update(int dt)
{
    // V96 (crash SIGSEGV em CleoFunctions::Update): os callbacks (onComplete) chamam WAIT() de novo e isso faz push_back
    // em waitFunctions ENQUANTO o loop passava por ele; o vector realocava e o iterador ficava apontando para memoria
    // liberada. Agora o loop trabalha numa COPIA e confere se o item ainda existe antes de mexer nele.
    std::vector<WaitFunction*> snapshot(waitFunctions);
    for(auto waitFunction : snapshot)
    {
        if (!WaitFnAlive(waitFunction)) continue;

        if(waitFunction->isConditionFunction)
        {
            auto fn = waitFunction->conditionFn;
            if (fn)
            {
                fn([waitFunction] () {
                    if (WaitFnAlive(waitFunction)) waitFunction->state = WAIT_FN_STATE::WAIT_FN_COMPLETED;
                }, [waitFunction] () {
                    if (WaitFnAlive(waitFunction)) waitFunction->state = WAIT_FN_STATE::WAIT_FN_CANCELLED;
                });
            }
            continue;
        }

        if(waitFunction->isTestFunction)
        {
            auto fn = waitFunction->testFn;
            bool result = fn ? fn() : false;
            if(result && WaitFnAlive(waitFunction)) waitFunction->state = WAIT_FN_STATE::WAIT_FN_COMPLETED;
            continue;
        }

        waitFunction->timePassed += dt;
        if(waitFunction->timePassed >= waitFunction->time)
        {
            waitFunction->state = WAIT_FN_STATE::WAIT_FN_COMPLETED;
        }
    }

    // separa o que terminou; remove da lista ANTES de chamar o callback (o callback pode criar novos WAIT)
    std::vector<WaitFunction*> ready;
    for(auto waitFunction : waitFunctions)
    {
        if(waitFunction->state == WAIT_FN_STATE::WAIT_FN_COMPLETED ||
           waitFunction->state == WAIT_FN_STATE::WAIT_FN_CANCELLED)
            ready.push_back(waitFunction);
    }

    for(auto waitFunction : ready)
    {
        if (!WaitFnAlive(waitFunction)) continue;
        const bool completed = waitFunction->state == WAIT_FN_STATE::WAIT_FN_COMPLETED;
        std::function<void()> cb = completed ? waitFunction->onComplete : waitFunction->onCancel;
        RemoveWaitFunction(waitFunction);
        try {
            if (cb) cb();
        } catch (...) {
            // evita excecao subir e matar o jogo
        }
    }
}

WaitFunction* CleoFunctions::AddWaitFunction(int time, std::function<void()> callback)
{
    WaitFunction* waitFunction = new WaitFunction();
    waitFunction->time = time;
    waitFunction->onComplete = callback;
    waitFunctions.push_back(waitFunction);
    return waitFunction;
}

void CleoFunctions::RemoveWaitFunction(WaitFunction* waitFunction)
{
    auto it = std::find(waitFunctions.begin(), waitFunctions.end(), waitFunction);
    if (it == waitFunctions.end()) return;
    waitFunctions.erase(it);
    delete waitFunction;
}

WaitFunction* CleoFunctions::AddWaitForFunction(std::string name, std::function<bool()> testFn, std::function<void()> callback)
{
    WaitFunction* waitFunction = new WaitFunction();
    waitFunction->time = 0;
    waitFunction->name = name;
    waitFunction->onComplete = callback;
    waitFunction->isTestFunction = true;
    waitFunction->testFn = testFn;
    waitFunctions.push_back(waitFunction);

    return waitFunction;
}

WaitFunction* CleoFunctions::AddCondition(std::function<void(std::function<void()>, std::function<void()>)> fn, std::function<void()> onComplete, std::function<void()> onCancel)
{
    WaitFunction* waitFunction = new WaitFunction();
    waitFunction->time = 0;
    waitFunction->onComplete = onComplete;
    waitFunction->onCancel = onCancel;
    waitFunction->isConditionFunction = true;
    waitFunction->conditionFn = fn;
    waitFunctions.push_back(waitFunction);

    return waitFunction;
}