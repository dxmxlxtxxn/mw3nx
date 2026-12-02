<p align="center">
  <img src="docs/banner.jpg" alt="MW3NX — Modern Warfare 3 para Nintendo Switch" width="100%">
</p>

<p align="center">
  <b>Call of Duty: Modern Warfare 3 (Xbox 360) en Nintendo Switch, recompilado de forma nativa.</b><br>
  Sin emulador: el código del juego se traduce a C++ y se compila para los núcleos ARM de la Switch.
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Nintendo%20Switch-E60012?style=for-the-badge&logo=nintendoswitch&logoColor=white" alt="Nintendo Switch">
  <img src="https://img.shields.io/badge/estado-en%20desarrollo-orange?style=for-the-badge" alt="Estado: en desarrollo">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licencia-GPL--3.0-blue?style=for-the-badge" alt="Licencia: GPL-3.0"></a>
</p>

---

> [!WARNING]
> **Todavía no es jugable.** El proyecto está en desarrollo: no hay ninguna versión publicada que instalar. La guía de
> instalación de abajo describe cómo será cuando salga la primera versión.

> [!IMPORTANT]
> **Este repositorio no incluye ni incluirá nunca datos del juego.** Necesitas tu propia copia original de Modern
> Warfare 3 para Xbox 360 y su actualización. Todo lo que se genera a partir de tus archivos es solo para ti y no se
> puede compartir.

## Contenido

[Qué es](#qué-es) · [Estado](#estado) · [Instalación](#instalación-cuando-esté-lista) · [Cómo funciona](#cómo-funciona) ·
[Compilar desde el código](#compilar-desde-el-código) · [Créditos](#créditos) · [Licencia](#licencia)

## Qué es

MW3NX es una **recompilación estática** del multijugador de Modern Warfare 3 para Xbox 360 (`default_mp.xex`, versión
del disco 0.0.0.2 con el **Title Update 24**). El código PowerPC del juego se traduce a C++ antes de jugar y se compila
para la Switch, de modo que no se emula nada mientras juegas. Un renderizador propio en Vulkan, sobre el driver NVK de
Mesa, dibuja los gráficos.

Está construido sobre **[mw2nx](https://github.com/kyokoxdev/mw2nx)**, el port de Modern Warfare 2 que hace lo mismo con
el motor anterior de la saga (IW4). MW3 usa IW5, su evolución directa, así que se reutiliza el runtime, el renderizador,
la canalización de shaders y el empaquetado; lo que cambia son las direcciones y los detalles propios de MW3.

## Estado

| Fase | Estado |
|---|---|
| Herramientas de compilación (ReXGlue, xexdump) | ✅ Hecho |
| Traducción del multijugador a C++ (26.373 funciones) | ✅ Hecho, sin errores de análisis |
| Adaptación de los parches de mw2nx a las direcciones de MW3 | 🟡 Lo esencial hecho ([docs/MW3.md](docs/MW3.md)) |
| Programa `mw3mp` (fuentes de mw2nx + direcciones de MW3) | ✅ Hecho |
| Compilación para Switch (devkitA64 + libnx) | ✅ `mw3mp.nro` compila |
| Biblioteca de shaders desde los fastfiles de MW3 | ✅ 14.367 shaders, los 16 mapas |
| Menú principal en una Switch real | ✅ Llega al menú y carga partidas (prueba 2, renderizador de emulación) |
| Partida jugable | ✅ 55-60 fps con la partida llena de bots (PGO + LTO + culling nativo) |
| Rendimiento: PGO, LTO, culling nativo | ✅ Hecho |
| Detalle de modelos, volumen de iluminación, 4 núcleos (NSP) | ⏳ Pendiente |
| Instalador para PC (shaders de MP y campaña, bots) | 🟡 Escrito, en pruebas |
| Bots en multijugador (Bot Warfare, menú en la cruceta) | ✅ Funcionando |
| Campaña y Operaciones Especiales (`mw3sp`) | 🟡 Direcciones listas, primera compilación |
| NSP único con campaña + multijugador | 🔜 Al final |

El registro técnico detallado, con cada dirección y su prueba, está en [docs/MW3.md](docs/MW3.md).

## Instalación (cuando esté lista)

La instalación será igual de sencilla que la de mw2nx: **un instalador para el PC que lee tu copia original** y **un
archivo para instalar en la Switch**.

### Lo que necesitas

- Una **Nintendo Switch con Atmosphère** (firmware personalizado).
- Tu **disco de Modern Warfare 3 para Xbox 360** convertido a ISO (versión USA o Europa).
- El **Title Update 24** de tu consola (el archivo `tu00000002_00000000`, que tu Xbox 360 descargó al actualizar el juego).
- Un PC con **Windows o Linux** y **Python 3.11 o superior**.
- Unos **15 GB libres** en el PC y espacio similar en la tarjeta SD.

### Archivos de cada versión

| Archivo | Para qué |
|---|---|
| `mw3nx-x.y.z.nsp` | **El juego completo para instalar en la Switch**: campaña, Operaciones Especiales y multijugador en una sola aplicación, con un solo icono. Cambias de modo desde los menús del juego, como en la Xbox 360, y todo comparte la misma partida guardada. |
| `mw3nx-setup-x.y.z.zip` | El instalador para el PC: lee tu ISO y tu actualización y prepara la tarjeta SD. |

Los `.nro` sueltos (`mw3mp.nro`, `mw3sp.nro`) solo se usan durante el desarrollo para probar cada parte.

### Pasos

1. **Prepara los archivos del juego en el PC.** Descomprime `mw3nx-setup-x.y.z.zip`, pon tu ISO y el archivo
   `tu00000002_00000000` en esa carpeta y ejecuta:
   ```
   python mw3nx_setup.py
   ```
   En Windows también puedes hacer doble clic. El instalador comprueba que el disco y la actualización son los correctos,
   extrae los archivos, descarga el compilador de shaders de Microsoft y genera la biblioteca de shaders **a partir de
   tu propia copia**. Tarda entre 10 y 40 minutos según el PC. El resultado queda en la carpeta `sd/`.
2. **Copia a la tarjeta SD.** Copia la carpeta `atmosphere` que hay dentro de `sd/` a la raíz de la tarjeta SD
   (combínala con la que ya existe).
3. **Instala el juego en la Switch.** Instala `mw3nx-x.y.z.nsp` con tu instalador de NSP habitual (por ejemplo,
   DBI o Tinfoil).
4. **Juega.** Abre *MW3NX* desde el menú HOME. Si falta algún archivo, el juego te dice cuál y dónde copiarlo, y arranca
   solo en cuanto está todo.



### Recomendaciones

- Usa **sys-clk** con un perfil para el ID del juego (se indicará al publicar la primera versión). mw2nx recomienda
  CPU 1785 MHz, GPU 614 MHz y memoria 2133 MHz; sin perfil, el multijugador pierde cerca de la mitad de los FPS.
- La primera vez que cargues cada mapa, los shaders se compilan y puede haber tirones; a partir de ahí, el mapa carga
  con la caché preparada.

## Cómo funciona

```
 tu disco + TU24          en el PC (al compilar)                       en la Switch
 default_mp.xex  ──▶  cargador: descifra, descomprime y parchea      mw3nx (.nsp / .nro)
 default_mp.xexp      generador ReXGlue: 26.373 funciones  ──▶       ├ código del juego recompilado
                      correcciones → C++ → GCC (LTO, PGO)            ├ runtime: kernel, memoria, hilos, archivos, audio
 fastfiles (.ff) ──▶  shaders → XenosRecomp → dxc          ──▶       ├ renderizador nativo → Vulkan (NVK)
                      → biblioteca de shaders                        └ capa Switch: hilos, núcleos, pantalla
```

- **Recompilación:** ReXGlue analiza el ejecutable de la Xbox 360 y genera una función C++ por cada función PowerPC.
- **Runtime:** la implementación del kernel y las bibliotecas de la Xbox 360 (derivada de Xenia) sustituye al sistema
  de la consola: memoria, hilos, archivos, sonido, mandos y red.
- **Gráficos:** la GPU no se emula. El renderizador lee los comandos que el juego envía a la GPU de la 360 y los dibuja
  con Vulkan. Los shaders del juego se traducen a SPIR-V al instalar, desde tu propio disco.

Los detalles técnicos están en [docs/technical.md](docs/technical.md) (heredado de mw2nx) y en [docs/MW3.md](docs/MW3.md).

## Compilar desde el código

Para desarrolladores. Necesitas Linux o WSL2, tu ISO y el TU24. Resumen:

```bash
# 1. Archivos del juego (nunca entran en el repositorio)
mkdir -p work/load_tu24
#    copia default_mp.xex (del disco) y default_mp.xexp (del TU24) en work/load_tu24/

# 2. Herramientas del host (LLVM/clang 21, CMake, Ninja)
python3 tools/fetch_thirdparty.py
cmake -S sdk -B out/host-linux -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_PROJECT_ReXGlue_INCLUDE=$PWD/cmake/host_tools_inject.cmake -DREXGLUE_HOST_HEADLESS=ON
cmake --build out/host-linux --target rexglue xexdump

# 3. Generar el C++ del multijugador y aplicar las correcciones
tools/codegen_mw3mp.sh
```

La compilación para Switch (devkitA64, libnx, Mesa NVK) sigue los pasos de [docs/building.md](docs/building.md) y se
adaptará a MW3 en cuanto esté lista.

## Créditos

### mw2nx, de kyokoxdev

> **MW3NX no existiría sin [mw2nx](https://github.com/kyokoxdev/mw2nx).** Todo el trabajo de base es de
> **kyokoxdev**: el runtime para Switch, el renderizador nativo en Vulkan, la canalización de shaders, el culling
> nativo, el empaquetado en NSP, el instalador para PC y el método completo para llevar un Call of Duty de Xbox 360 a
> la Switch. Este proyecto toma ese trabajo y lo adapta a Modern Warfare 3: las direcciones, los formatos y los
> detalles propios de IW5. Si te gusta MW3NX, ve a darle una estrella a mw2nx.

### Otros proyectos

- **[ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)**: la recompilación estática de la Xbox 360.
- **[Xenia](https://github.com/xenia-project/xenia)**: el kernel y las bibliotecas de la Xbox 360 en los que se basa el
  runtime.
- **XenonRecomp / XenosRecomp**: la traducción de shaders.
- **mesa-switch**, **devkitPro** y **libnx**: el driver Vulkan y las herramientas para Switch.
- **[Bot Warfare para IW5](https://github.com/ineedbots/iw5_bot_warfare)**, de INeedGames / INeedBots y sus
  colaboradores: los bots del multijugador.
- **[CoD Xe](https://github.com/michaeloliverx/codxe)**, de michaeloliverx: el método para cargar scripts y bots en la versión de Xbox 360.
- **[gsc-tool](https://github.com/xensik/gsc-tool)**, de xensik: el compilador de scripts GSC.
- **[libmspack](https://www.cabextract.org.uk/libmspack/)**: la descompresión LZX de los fastfiles.

La lista completa de proyectos y licencias está en [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). La documentación
original de mw2nx se conserva en [docs/README-mw2nx.md](docs/README-mw2nx.md).

## Licencia

GPL-3.0, como mw2nx. Ver [LICENSE](LICENSE).

Proyecto de aficionados, sin relación con Activision, Infinity Ward, Sledgehammer Games, Microsoft ni Nintendo. *Call of
Duty* y *Modern Warfare* son marcas de Activision. No se distribuye ningún archivo del juego: hace falta una copia
original.
