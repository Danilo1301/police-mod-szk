# Police Mod SZK

Police mod for GTA SA Mobile, 32 and 64 bits.

> PT-BR: [Versão em português](README.md)

## Required libs

Before installing the mod, you need [AML (AndroidModLoader)](https://github.com/RusJJ/AndroidModLoader) in your game and the mods below.

### MenuSZK (libMenuSZK), recommended version 2.2.1 or the most recent
Required. Provides the menus, widgets and sounds.
Github: https://github.com/Danilo1301/menu-szk

### BASS Mod (libBASSMod.so), recommended version 1.0.0.0
Needed for sound (radio, voices and callouts).
Github: https://github.com/AndroidModLoader/BASSMod/releases

### Optional

- [GiroflexVSL](https://github.com/Danilo1301/giroflex-vsl-mobile): emergency lights and sirens on police vehicles, synced with the backup units
- MultiRemap: to change the police vehicle paintjobs

The mod **no longer needs CLEO**.

## How to install

1. Make sure you have the GTA SA AML 1.4.0 apk installed (2.00 or 2.10) (available on the AML Discord), plus game data downloaded from the internet, or just the OBB
2. Download the mod .zip from [Releases](https://github.com/Danilo1301/police-mod-szk/releases)
3. Inside the .zip, copy the `com.rockstargames.gtasa` folder to where your data is (`Android/data/`, for example)

Video tutorial (recorded with an old version): https://youtu.be/cx6SPqwhN8o

### Radio 3D model (optional)

1. Open the `Radio` folder in the .zip
2. Put what is in `to gta3.img` into `com.rockstargames.gtasa/files/texdb/gta3.img` (the .dff needs GTA IMG Tool)
3. Put what is in `to gta3.txt` into `com.rockstargames.gtasa/files/texdb/gta3/` (the texture needs TXD Tool)

## How to use

1. Start the game and tap the **vest button** at the top of the screen. This opens the duty start menu: choose the service, police station, uniform, partners, weapons and vehicle. At the end, the other buttons show up. Each step can be turned off in the test menu, under **Automatic selection**
2. **Hand button**: pull over pedestrians and vehicles
3. **Radio button**: opens the police radio. Use the arrows to change screens, the select button to choose and the close button to go back

The vest button has to be tapped every time you open the game.

To get another kind of service, open on the radio the callouts screen > choose callouts > choose service.

## Features

**Services**
- Police, Rescue, Forensics and Firefighters

**Callouts**
- Bank, ATM and armored car robbery
- Pursuit, stolen vehicle and abandoned vehicle
- Shootout, favela shootout and police car ambush
- Home invasion, kidnapping, drug dealing and dispute
- Wanted search, prisoner transfer, injured victim, fire and forensics
- Level filter and configurable time between callouts

**Pull over**
- Ask for ID, driver's license and vehicle papers
- ID, plate and chassis lookup
- Frisk people and search vehicles
- Breathalyzer, conversations and tickets
- Handcuff, escort, put in the police car or trunk
- Seize items, call a tow truck and call a car to transport the suspect

**Backup**
- Police cars, convoy and helicopter
- Partners on foot and in the car, with a recruit option
- Rescue, coroner and firefighters by radio
- Stop traffic or slow it down

**Vehicle**
- Fuel and gas stations
- Seatbelt, engine, headlights and door lock
- Onboard computer

**World**
- Police stations and hospitals, with map markers
- Automatic GPS to the callout
- Widgets that can be moved and resized

## Mod files

Everything is in `mods/data/policeModSZK`:

- `assets/`: images and audio
- `data/police_vehicles/`: police vehicles and helicopters
- `data/police_stations/`, `data/hospitals/`, `data/gas_stations/`: police stations, hospitals and gas stations
- `data/items/`, `data/conversations/`, `data/names/`: searchable items, conversations and names

## Languages

Texts are in `mods/data/localization/policeModSZK/` (`english.ini`, `portuguese-br.ini`, `spanish.ini`, `indonesian.ini`). The language is the one selected in MenuSZK.

## Troubleshooting

**The vest button does not show up**: check that MenuSZK is installed in the `mods` folder.

**No sound**: check that `libBASSMod.so` is in the `mods` folder.

## Links

- [Changelog](docs/CHANGELOG.txt) (in Portuguese)
- [Discord](https://discord.gg/n3PGWaGueu)

## Credits

- Made with [AML](https://github.com/RusJJ/AndroidModLoader)
- Made by DaniloSZK, with CapTwilight007, SAPMMODS, CORINGAHACKERTVOFICIAL and mglmagalhaesyt
