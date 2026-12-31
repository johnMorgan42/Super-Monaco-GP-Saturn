# Software that the web page uses

Each part keeps its own licence. The rest of this repository is not covered by them.

| Part | Where | What it does here | Licence |
|---|---|---|---|
| [GCC](https://gcc.gnu.org/) 13.2.0 (SuperH) and 13.3.0 (68000), the C compiler `cc1` | `web/toolchain/*-cc1.*` | compiles the game and the sound program | [GPL 3](https://www.gnu.org/licenses/gpl-3.0.html) |
| libgcc 13 | `web/toolchain/*-libgcc.a` | a few arithmetic routines | GPL 3 with the [GCC Runtime Library Exception](https://www.gnu.org/licenses/gcc-exception-3.1.html) |
| [GNU binutils](https://www.gnu.org/software/binutils/) 2.42, the assembler and linker | `web/toolchain/*-as.*`, `*-ld.*` | put the programs together | [GPL 3](https://www.gnu.org/licenses/gpl-3.0.html) |
| [GMP](https://gmplib.org/) 6.3.0, [MPFR](https://www.mpfr.org/) 4.2.1, [MPC](https://www.multiprecision.org/mpc/) 1.3.1 | inside GCC | arithmetic | LGPL 3 |
| [Pyodide](https://github.com/pyodide/pyodide) 0.27.7 | `web/pyodide/` | runs the translators and converters, with CPython 3.12 | [MPL 2.0](https://github.com/pyodide/pyodide/blob/0.27.7/LICENSE), CPython: [PSF](https://docs.python.org/3.12/license.html) |
| [NumPy](https://github.com/numpy/numpy) 2.0.2 | `web/pyodide/` | arithmetic | [BSD](https://github.com/numpy/numpy/blob/v2.0.2/LICENSE.txt) |
| [Capstone](https://www.capstone-engine.org/) 5.0.9 | `web/tools/small.wasm` | reads the arcade's 68000 programs | [BSD](https://github.com/capstone-engine/capstone/blob/5.0.9/LICENSE.TXT) |
| [z80](https://github.com/kosarev/z80) 1.2.0 by Ivan Kosarev | `web/tools/small.wasm` | reads the arcade's sound program | [MIT](https://github.com/kosarev/z80/blob/master/LICENSE) |
| FD1094 decryption, ported to Python from [MAME](https://github.com/mamedev/mame) (Nicola Salmoria, Andreas Naive, Charles MacDonald) | `translate/fd1094.py` | decrypts the arcade's main program | [BSD 3-Clause](https://opensource.org/license/bsd-3-clause) |

GCC and binutils are unchanged. `web/src/toolchain.sh` has the exact sources and every command that made the files in `web/toolchain/` and `web/tools/`,
so anyone can make them again. The sources: [GCC 13.2.0](https://github.com/gcc-mirror/gcc/tree/releases/gcc-13.2.0) and [13.3.0](https://github.com/gcc-mirror/gcc/tree/releases/gcc-13.3.0),
[binutils 2.42](https://ftp.gnu.org/gnu/binutils/).

While it builds a disc the page also loads the standard boot header of Saturn discs from [libyaul](https://github.com/yaul-org/libyaul) on GitHub.
