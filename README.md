# Police Mod SZK

Mod de polícia para GTA SA Mobile, em 32 e 64 bits.

> EN: [English version](README_EN.md)

## Libs necessárias

Antes de instalar o mod, você precisa ter o [AML (AndroidModLoader)](https://github.com/RusJJ/AndroidModLoader) no seu jogo e os mods abaixo.

### MenuSZK (libMenuSZK), versão recomendada 2.2.1 ou mais recente
Obrigatório. Faz os menus, widgets e sons.
Github: https://github.com/Danilo1301/menu-szk

### BASS Mod (libBASSMod.so), versão recomendada 1.0.0.0
Necessário para ter som (rádio, vozes e ocorrências).
Github: https://github.com/AndroidModLoader/BASSMod/releases

### Opcionais

- [GiroflexVSL](https://github.com/Danilo1301/giroflex-vsl-mobile): giroflex e sirenes nas viaturas, sincronizado com as viaturas de apoio
- MultiRemap: para trocar a pintura das viaturas

O mod **não precisa mais do CLEO**.

## Como instalar

1. Certifique-se de ter instalado o apk GTA SA AML 1.4.0 (2.00 ou 2.10) (disponível no Discord do AML), além de uma data da internet ou apenas OBB
2. Baixe o .zip do mod em [Releases](https://github.com/Danilo1301/police-mod-szk/releases)
3. Dentro do .zip, copie a pasta `com.rockstargames.gtasa` para onde fica sua data (em `Android/data/`, por exemplo)

Vídeo tutorial (gravado em uma versão antiga): https://youtu.be/cx6SPqwhN8o

### Modelo 3D do rádio (opcional)

1. Abra a pasta `Radio` do .zip
2. Coloque o que estiver em `to gta3.img` dentro de `com.rockstargames.gtasa/files/texdb/gta3.img` (o .dff precisa do GTA IMG Tool)
3. Coloque o que estiver em `to gta3.txt` dentro de `com.rockstargames.gtasa/files/texdb/gta3/` (a textura precisa do TXD Tool)

## Como usar

1. Entre no jogo e toque no **botão do colete**, no topo da tela. Isso abre o início de serviço: escolha o serviço, a delegacia, a farda, os parceiros, as armas e a viatura. No fim, os outros botões aparecem. Cada etapa pode ser desligada no rádio, no menu de testes, em **Seleção automática**
2. **Botão da mão**: abordagem de pedestres e veículos
3. **Botão do rádio**: abre o rádio da polícia. Use as setas para passar as telas, o botão de selecionar para escolher e o de fechar para voltar

O botão do colete precisa ser tocado cada vez que você abre o jogo.

Para receber outro tipo de serviço, abra no rádio `Ocorrências` > `Escolher ocorrências` > `Escolher serviço`.

## Features

**Serviços**
- Policial, Resgate, Polícia Científica e Bombeiros

**Ocorrências**
- Assalto a banco, caixa eletrônico e carro-forte
- Perseguição, veículo roubado e veículo abandonado
- Tiroteio, tiroteio na favela e emboscada contra viatura
- Invasão domiciliar, sequestro, tráfico de drogas e desentendimento
- Busca de procurado, condução de detido, vítima ferida, incêndio e perícia
- Filtro por nível e tempo entre ocorrências configurável

**Abordagem**
- Pedir RG, CNH e documento do veículo
- Consulta de RG, placa e chassi
- Revista de pessoas e veículos
- Bafômetro, conversa e multas
- Algemar, conduzir, colocar na viatura ou no porta-malas
- Apreender itens, chamar guincho e chamar viatura para conduzir

**Apoio**
- Reforço de viaturas, comboio e helicóptero
- Parceiros a pé e na viatura, com opção de recrutar
- Resgate, IML e bombeiros pelo rádio
- Parar o trânsito ou reduzir a velocidade

**Veículo**
- Gasolina e postos de abastecimento
- Cinto de segurança, motor, faróis e trava das portas
- Computador de bordo

**Mundo**
- Delegacias e hospitais, com marcadores no mapa
- GPS automático até a ocorrência
- Widgets que dá para mover e redimensionar

## Arquivos do mod

Tudo fica em `mods/data/policeModSZK`:

- `assets/`: imagens e áudios
- `data/police_vehicles/`: viaturas e helicópteros
- `data/police_stations/`, `data/hospitals/`, `data/gas_stations/`: delegacias, hospitais e postos
- `data/items/`, `data/conversations/`, `data/names/`: itens da revista, conversas e nomes

## Idiomas

Os textos ficam em `mods/data/localization/policeModSZK/` (`english.ini`, `portuguese-br.ini`, `spanish.ini`, `indonesian.ini`). O idioma é o escolhido no MenuSZK.

## Problemas

**O botão do colete não aparece**: confira se o MenuSZK está instalado na pasta `mods`.

**Sem som**: confira se a `libBASSMod.so` está na pasta `mods`.

## Links

- [Changelog](docs/CHANGELOG.txt)
- [Discord](https://discord.gg/n3PGWaGueu)

## Créditos

- Feito com [AML](https://github.com/RusJJ/AndroidModLoader)
- Feito por DaniloSZK, com CapTwilight007, SAPMMODS, CORINGAHACKERTVOFICIAL e mglmagalhaesyt
