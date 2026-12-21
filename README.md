# Libs necessárias

Antes de instalar o mod, você precisa ter alguns mods necessários para seu funcionamento

### Cleo Mod (libCLEOMod.so), versão recomendada 2.0.1.9
Disponível no Discord do AML

### SA Utils (libSAUtils.so), versão recomendada 1.6
Disponível no Discord do AML

### BASS Mod (libBASSMod.so), versão recomendada 1.0.0.0
Github: https://github.com/AndroidModLoader/BASSMod/releases

### Script Commands (libScriptCommands.so), versão recomendada 1.0
Github: https://github.com/Danilo1301/script-commands-mobile

### MenuSZK, versão recomendada 1.0
Github: https://github.com/Danilo1301/menu-szk-mobile-releases

# Como instalar

Vídeo tutorial: https://youtu.be/cx6SPqwhN8o

1. Baixe o .zip do mod em [Releases](https://github.com/Danilo1301/police-mod-szk-mobile/releases)
2. Dentro do .zip, copie a pasta "com.rockstargames.gtasa" para onde fica sua data (em Android/data/ por exemplo)

Agora para instalar o modelo 3d do rádio:

1. Abra a pasta "Radio"
2. O que tiver dentro da pasta "to gta3.img", você vai precisar colocar em "com.rockstargames.gtasa/files/texdb/gta3.img". Para colocar o .dff você precisa do aplicativo do GTA IMG Tool
3. O que tiver dentro da pasta "to gta3.txt", você vai precisar colocar em "com.rockstargames.gtasa/files/texdb/gta3/". Para colocar a textura você precisa do aplicativo do TXD Tool


# Desenvolvimento

## Compilar e enviar para o celular

No VS Code, abra o `build and move.ps1` e aperte F5. Ele compila com o ndk-build (caminho do NDK em `NDKPath.txt`)
e envia com o adb os arquivos listados em `.automove/files.txt` (só os que mudaram).

- `libPoliceModSZK.so`: 32 bits (armeabi-v7a)
- `libPoliceModSZK_64.so`: 64 bits (arm64-v8a)

## Pastas

| Pasta | Conteúdo |
|---|---|
| `src/` | código do mod |
| `include/`, `aml/`, `aml-psdk/` | headers e SDKs |
| `GAME_FOLDER/` | arquivos que vão para dentro de `com.rockstargames.gtasa/` |
| `docs/` | histórico de alterações e lista de áudios opcionais |
| `unused/` | arquivos fora do build |

## Idiomas

Os textos ficam em `GAME_FOLDER/mods/data/localization/policeModSZK/` (`english.ini`, `portuguese-br.ini`,
`spanish.ini`, `indonesian.ini`). No código, use `GetTranslatedText("t_minha_key")`, com a key em inglês,
e adicione a key nos quatro arquivos. O texto vem do menuSZK_v2 (32 e 64 bits, `src/Localization.cpp`), no idioma escolhido nele.
