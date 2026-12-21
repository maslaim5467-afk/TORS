# TORS-PNG RGBA8 conversion — PNG Suite experiment 001

**Status: PASS — exact byte equality with Pillow on six real PNG files.**

## Method

The C17 tool `tors-format-png-decode-rgba8-file` converts each source PNG to
tightly packed RGBA8. The workflow then loads the same source with Pillow,
calls `convert("RGBA")`, and compares the complete byte sequence. Every
sample produced 4,096 RGBA bytes (32×32×4).

The four transparency-focused samples and two alpha-channel samples are
downloaded from PNG Suite's mirrored repository at pinned commit
`7f456bacda07112e5047965cb4a0dfe1325c2190`. The workflow verifies each
source Git blob identifier before decoding.

## Results

| Sample | Source profile | Input bytes | Git blob SHA-1 | Input SHA-256 | RGBA8 SHA-256 | Result |
|---|---|---:|---|---|---|---|
| `tp0n0g08.png` | 8-bit grayscale + tRNS | 719 | `333465fcdc9f10f7f25b2d999b558f5421983ecc` | `a253e055d8cd94049cd95e9392e7aa60f3d5c922a8f0cccb84762b0c5f547545` | `6930bf323b5f045b6977f99ce52c2082b781bc067aac66e53dad71a627784e0b` | PASS |
| `tp0n2c08.png` | 8-bit RGB + tRNS | 1,594 | `fc6e42cb420fd08ecd78340256157fa5f8a22934` | `5dced3fde56b950e61ce86f4ad54458336f66389ce8ca68524d4fd8ec546ff5b` | `13421e1c169afaeb1e1170ed5c1dd26dee7d37a38d14c427f89171bb0a80bb3f` | PASS |
| `tp0n3p08.png` | 8-bit indexed palette + tRNS | 1,476 | `69a69e5872234d96cab4cbb017a0933fbfedba81` | `da40ddb18bd45db32ed03dc89e2250b096d808efe975a88477e4f5a91a4677c9` | `fcfd3c6af7fcfc3f3bcca2fed5f85c8b2ff9ee495a5190d20110141b4250eb2e` | PASS |
| `tp1n3p08.png` | 8-bit indexed palette + tRNS variant | 1,483 | `a6c9f35a86271c056e955f637a8769381eb03827` | `50bc927fe6cf1816454a7c27f8c743734be8db45e37e5ee3ede540f4e895e6c5` | `444403e441924fcd036c85bac271d92d399859bbba3dceb82f29ff90811fb138` | PASS |
| `basi4a08.png` | 8-bit grayscale-alpha, Adam7 | 214 | `398132be5faadf83e159ac59c212213bcd43a894` | `dfae01a4548e30519157bb51ce29d4de3b35b74288e9568b4d5911de01c6048b` | `76b94a71d3c183a362c2cf6a46ebb50adc9d3a25a89bc0afc46fda6dbb002509` | PASS |
| `basi6a08.png` | 8-bit RGBA, Adam7 | 361 | `aecb32e0d9e347ccdcab5d7fdad2dde7aef9da8a` | `fe70ea20c8447e82abb7bc9dd05344a61a4631cc69e0974378df8f6263af0337` | `2eb6a2cb3166e9c188add371157e9f81caa18fdf34d218844ed930b53b7431d2` | PASS |

**Comparison result: 6/6 samples passed; 24,576 of 24,576 RGBA output bytes
matched Pillow exactly.**

## Reproducibility

- PNG Suite mirror: https://github.com/gagern/pngjs2
- Pinned source commit:
  `7f456bacda07112e5047965cb4a0dfe1325c2190`
- PNG Suite license:
  https://github.com/gagern/pngjs2/blob/7f456bacda07112e5047965cb4a0dfe1325c2190/test/in/PngSuite.LICENSE
- Dedicated PNG workflow:
  https://github.com/maslaim5467-afk/TORS/actions/runs/50812615956
- Repository-wide C17 workflow:
  https://github.com/maslaim5467-afk/TORS/actions/runs/50812616029

Both workflows completed successfully for commit
`af9ccdf63155bbf2b5ec6eacc202fba336a39ae0`.

## Scope

This is exact RGBA8 output evidence for the six listed 32×32 files. It
demonstrates grayscale tRNS, RGB tRNS, indexed palette transparency,
grayscale-alpha, RGBA, and Adam7 alpha-channel conversion on these samples.
It does not prove all valid PNG files, every 16-bit alpha conversion case,
ICC/color-profile behavior, gamma correction, or every ancillary-chunk rule.

The existing packed scanline API remains available for preserving original
sample depth and byte layout. RGBA8 conversion is a display-oriented
representation and is not lossless with respect to 16-bit source precision.
No PNG encoder, TORS-PNG compression protocol, compression ratio, or network
saving is claimed.
