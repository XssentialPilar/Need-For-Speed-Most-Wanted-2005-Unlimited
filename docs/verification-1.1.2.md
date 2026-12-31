# Unlimited Manager 1.1.2 verification

[Published file checksums](checksums/v1.1.2.txt) · [Manager tests](../tests/verify_manager.py) · [Input tests](../tests/controllers/test_split_input.cpp)

## Scope

The installation checks used disposable Windows PC 1.3 directories. The resource counts below describe catalog destinations. They include localized movie slots that may be absent from an individual game installation.

| Check | Result |
| --- | --- |
| Manager selection | Essentials remained the default with no ZIP, either ZIP and both ZIPs present. Conflicting and incomplete inputs were rejected. |
| Resource catalogs | Verified 748 Pure and 819 Xtreme paths. The 748 shared paths have the same content. Each includes the complete 295-file HUD group. |
| [Google Drive downloads](player-guide.md#resource-profiles) | The size and SHA-256 of each shared ZIP matched the local archive and the Manager catalog. All 715 distinct Xtreme payloads passed ZIP CRC and SHA-256 checks. |
| Installation and backups | Tested both profiles on disposable copies. The final Pure run includes the HD interface. Xtreme was installed before the Pure-only HUD change and its catalog was checked again afterward. |
| Updates and repairs | Ran the published Manager without ZIPs on fixtures with 1.1.0, 1.1.1 and 1.1.2 runtimes. It backed up the older DLLs, restored missing controller, DISCX, lighting and texture files, and preserved the existing INI and a file in the music folder. |
| Localization | Checked 43 custom entries in each of 12 languages and 3,514 Inno Setup language entries. |
| Digital steering | Simulated shared keyboard input for two, three and four players, including taps, release, reversal, opposite keys, remapping, menus and focus changes. |
| Analog controls | Four simulated pads passed axis, trigger and disconnection checks. |

The packaged `d3d9.dll` SHA-256 is `54a8b12e2b6ea86cf171b18b6d004c619fea44ea1c3c0833471fcc194807777`.

## Remaining checks

These checks do not measure physical input latency or the feel of individual cars in a live race. Compare solo and split-screen runs on the same track and frame limit. Try short steering corrections, sustained turns and direction changes with different cars and tuning settings. Report the player count, input device and bindings along with any reproduction steps.
