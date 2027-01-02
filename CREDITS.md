# Credits

| What | Used for | Licence |
|---|---|---|
| [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk), John Törnblom | toolchain, start code and system library, linked into every `.elf` | GPL-3.0-or-later. Whoever gets an `.elf` from us must be able to get the source |
| LLVM libc++, part of the SDK | the loader's standard library | Apache-2.0 with LLVM exception |
| [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 3.6.8, its contributors | the safe connection to GitHub, linked into `Chancla.elf` | Apache-2.0 or GPL-2.0-or-later, here Apache-2.0 |
| The root certificates of [Mozilla](https://www.mozilla.org/about/governance/policies/security-group/certs/), as [curl](https://curl.se/docs/caextract.html) hands them out | who is trusted on that connection, inside `Chancla.elf` | [MPL-2.0](https://www.mozilla.org/MPL/2.0/). `get-tls.sh` has the address of the very list |
| [OpenLeonidaMenu](https://github.com/jamesst20/OpenLeonidaMenu), James St-Pierre | most addresses in `facts/`, for both versions; lists in `data/`: places, vehicles, people, outfits, weapons and names of their pictures; names of vehicle parts; how single clothes and the parts of guns are changed; what works on copies that hide their code | MIT, below |
| [ViceHook](https://github.com/0x000NULL/vicehook), Ethan Aldrich | names of objects and some places in `data/`; how stars and police work | MIT, below |
| [VISE](https://github.com/letilav0/vise), letilav0 | makes and names in `data/vehicles.tsv`; how attaching, collision and fleeing take their values; nitro | MIT, below |
| [GTAVI-Native-Database](https://github.com/RAGEngineer/GTAVI-Native-Database) and the NativeDB of ScriptHook VI | what natives do | MIT, and [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| [gta6-hash-database](https://github.com/NotHGM/gta6-hash-database), NotHGM and those it names | names of 10,097 of the objects and of all animations in `data/` | MIT, below |
| [Kerosene](https://github.com/ACDevkit/Kerosene), ACDevkit | names, colours and numbers of the single clothes, hair and tattoos in `data/pieces.tsv`; how the record of training, weight and meals lies in memory and what comes with a level, the number of the map | MIT, below |
| [VIModLoader](https://github.com/flashierpeak/VIModLoader), flashierpeak | three addresses, those of the natives added since build 10, and the table that all natives in `facts/` were compared with | GPL-3.0 |
| [FireRate](https://github.com/kazmodding/FireRate), kazmodding, and [fire-rate-fix](https://github.com/kGierek/fire-rate-fix), kGierek | that the time from shot to shot is in a table for each class of guns, its number, and the way from the hand to the gun. Facts only, no code | GPL-3.0-or-later |
| [VIper](https://github.com/viper-community/viper), its community | which number of a character is the most focus. Facts only, no code | GPL-3.0 |

No code of somebody else is in this repository: `get-sdk.sh` and `get-tls.sh` fetch what the files are linked with. What is known about the game was learned from the work of others, as facts only: the projects above, vi-natives (ragetools), kerosene-convoy (distrlct1), OpenVault (S3RAPH-1M), OpenLeonidaLoader (bizkut) after LeonidaLoader (AlexZero), gta6-menu-base (OnlyMoisties), Leonida Enhanced Edition, and kstuff-ng (EchoStretch and others). Thank you.

The names of vehicles, people, weapons, places, outfits, objects and animations are the game's own. They and the keys next to them are all that comes from the game: no code, pictures, sounds, texts or other files of it are in here. The icons are drawn for Chancla. The pictures in `pictures/` show the menu in front of a drawn scene, not the game.

## OpenLeonidaMenu
```
MIT License

Copyright (c) 2026 James St-Pierre

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## ViceHook
```
MIT License

Copyright (c) 2026 Ethan Aldrich

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## VISE
```
MIT License

Copyright (c) 2026 letilav0

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## gta6-hash-database
```
MIT License

Copyright (c) 2026 NotHGM

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Kerosene
```
MIT License

Copyright (c) 2026 ACDevkit and the Kerosene contributors (https://github.com/ACDevkit/Kerosene, https://kerosene.gg)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
