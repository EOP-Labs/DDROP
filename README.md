# DDROP
The Darkest Dungeon Roster Overhaul Project (DDROP) is designed to organize your heroes into customizable parties

[![Discord Link](https://img.shields.io/discord/713369537948549191?color=red&label=Discord&style=for-the-badge)](https://discord.gg/Epqjm8u2WK)


## **Download**
[![Latest release](https://img.shields.io/github/v/release/EOP-Labs/DDROP?include_prereleases)](https://github.com/EOP-Labs/DDROP/releases)

## **Release Notes**
***First public release of Darkest Dungeon Roster Overhaul Project.***
***Steam and GOG compatibility for latest x64 versions of the game***

## **Installation**

1. Download and extract DDROP-v*.zip
2. Start Darkest Dungeon
3. Launch the DDROP executable

## **Usage**

1. Ctrl+M - create new group(or in UI press "Add group")
2. Right click on group label - rename/delete group
3. Left click on group corner - collapse/expand group
4. Drag hero on group label - add to group
5. Drag hero to "Ungrouped" button - remove from group
6. Dragging between groups supported


## **Ingame view**

![PREVIEW](DDROP_INGAME.png)

## **Build**
Use CMake 3.20 or newer and Visual Studio with the Desktop development with C++ workload. The first configure downloads the pinned AsmJit source.

```
cmake -S . -B ../ddrop-build -A x64
cmake --build ../ddrop-build --config Release
```

The `Release` directory contains `DDROP.exe` and `DDROPlib.dll`. Keep them in the same directory.
