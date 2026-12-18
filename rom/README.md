# FT81x ROM image

`ft81x.rom` is the FT81x ROM area `0x1E0000`–`0x2FFFFF` (1152 KB, 1 179 648 bytes): the ROM fonts 16 to 34, the font table at `ROM_FONTROOT` (`0x2FFFFC`, which holds `0x00201EE0`) and the tables the coprocessor uses, such as the `CMD_GRADIENT` ramp, the sine table and the `CMD_LOGO` pictures. A host passes it in `EveConfig.romImage`; see [docs/usage.md](../docs/usage.md#8-the-rom-image).

SHA-256: `eb2910577b3d636ae080943ded126eed2700ead9f291218b477b1b651506102e`

## Rights

The ROM contents are the work of **Bridgetek Pte. Ltd.** (formerly Future Technology Devices International Ltd., FTDI), and all rights in them belong to Bridgetek. They are **not** covered by this repository's MIT license, which applies to the library's own code only.

The same image is contained in Bridgetek's own EVE emulator, which Bridgetek distributes publicly with its EVE tools. It is included here only so that the library and its examples can draw the chip's built-in fonts and gradients, as the chip does. If you are the rights holder and want it removed, open an issue and it will be taken down.
