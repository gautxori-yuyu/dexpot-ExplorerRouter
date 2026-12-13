# ExplorerRouter

**Enruta y organiza automáticamente las ventanas del Explorador de Windows entre escritorios virtuales mediante expresiones regulares.**

*Automatically routes and organizes Windows Explorer windows across virtual desktops using regular expressions.*

---

## 🇪🇸 Español

**ExplorerRouter** es un plugin nativo en C++ (Win32) diseñado originalmente para **Dexpot** y compatible también en **modo autónomo (Standalone)** con los escritorios virtuales nativos de **Windows 10 / 11**.

### ✨ Características principales

* **Enrutamiento por Expresiones Regulares (Regex):** Evalúa en orden de prioridad las rutas de tus carpetas abiertas y las mueve automáticamente al escritorio asignado (o las mantiene en el escritorio actual con *"Detener aquí"*).
* **Doble modo de funcionamiento:**
  * **Modo Plugin (Dexpot):** Se integra en el menú de Dexpot, respeta ventanas *Sticky* y aplica excepciones de cambio (`DEX_EXCEPTION_DONTMOVE`) para evitar conflictos con las reglas nativas de Dexpot.
  * **Modo Standalone (Windows 10 / 11):** Funciona de forma independiente en la bandeja del sistema utilizando `VirtualDesktopAccessor.dll` y guardando su configuración en `ExplorerRouter.ini`.
* **Integración con Stardock Groupy:** Detecta pestañas agrupadas (`GP_LINK`), cohesiona el grupo entero hacia el escritorio mayoritario (dando prioridad a la pestaña activa) e incluye protección anti-bucles (*cooldown*) y botón para traer un grupo completo al escritorio actual.
* **Prevención de duplicados:** Si abres una carpeta que ya está abierta en otro escritorio, cierra la nueva instancia, salta a ese escritorio y activa la ventana existente.
* **Ventana de Captura con Previsualización Cromática en Vivo:**
  * Permite inspeccionar todas las carpetas abiertas, crear reglas de un clic (individuales o combinadas `^(ruta1|ruta2)` para grupos) y ordenar por columnas.
  * **Resaltado en tiempo real:** Al escribir una regex (verde) o seleccionar una regla de la lista (azul), reordena y centra automáticamente las coincidencias, atenuando en gris claro las carpetas ya interceptadas por reglas superiores.
* **Snapshots temporales de sesión:** Guarda estados puntuales de tus ventanas abiertas en memoria durante la sesión actual sin alterar tu configuración maestra.
* **Bajo consumo de CPU:** Utiliza eventos ligeros de Windows (`SetWinEventHook`) y caché de expresiones regulares precompiladas.
* **Bilingüe:** Interfaz y tooltips completos en **Español** e **Inglés**.

### 🛠️ Compilación e Instalación

1. Abre el proyecto en **Visual Studio** (compatible desde **VS 2012** en adelante, arquitectura **Win32 / x86** para Dexpot).
2. Compila en modo **Release**.
3. **Para usar con Dexpot:** Copia `ExplorerRouter.exe` dentro de la carpeta `plugins\` de Dexpot y actívalo desde *Configuración → Plugins*.
4. **Para usar en Windows 10 / 11 (sin Dexpot):** Ejecuta `ExplorerRouter.exe` directamente desde cualquier carpeta (junto a `VirtualDesktopAccessor.dll` si usas escritorios nativos de Windows 11).

---

## 🇺🇸 English

**ExplorerRouter** is a native C++ (Win32) plugin originally built for **Dexpot**, also supporting **Standalone mode** for native virtual desktops on **Windows 10 / 11**.

### ✨ Key Features

* **Regular Expression Routing:** Evaluates open folder paths in priority order and automatically moves them to the target virtual desktop (or keeps them on the current desktop using *"Stop here"*).
* **Dual Operation Mode:**
  * **Plugin Mode (Dexpot):** Integrates into Dexpot's menu, respects *Sticky* windows, and sets switching exceptions (`DEX_EXCEPTION_DONTMOVE`) to prevent conflicts with Dexpot's built-in rules.
  * **Standalone Mode (Windows 10 / 11):** Runs independently from the system tray using `VirtualDesktopAccessor.dll` and stores settings in `ExplorerRouter.ini`.
* **Stardock Groupy Support:** Detects grouped tabs (`GP_LINK`), moves entire tab groups together to the winning desktop (prioritizing the active tab), prevents ping-pong loops with a smart cooldown, and allows bringing an entire group to the current desktop.
* **Duplicate Prevention:** If you open a folder that is already open on another desktop, it closes the duplicate window, switches to that desktop, and focuses the existing one.
* **Live Color-Coded Capture Window:**
  * Inspect all open Explorer windows, create single or combined `^(path1|path2)` rules with one click, and sort by any column.
  * **Real-time visual preview:** Typing a regex (green) or selecting a rule (blue) automatically sorts and centers matching folders while dimming folders already captured by higher-priority rules in light gray.
* **Temporary Session Snapshots:** Capture your current workspace layout in memory for the active session without modifying your master ruleset.
* **Low CPU Footprint:** Driven by lightweight Windows hooks (`SetWinEventHook`) and precompiled regex caching.
* **Bilingual UI:** Full interface and tooltips in **English** and **Spanish**.

### 🛠️ Build & Installation

1. Open the solution in **Visual Studio** (compatible with **VS 2012** and newer, **Win32 / x86** target for Dexpot).
2. Build in **Release** configuration.
3. **With Dexpot:** Place `ExplorerRouter.exe` inside Dexpot's `plugins\` folder and enable it under *Settings → Plugins*.
4. **Standalone (Windows 10 / 11):** Run `ExplorerRouter.exe` directly from any folder (place `VirtualDesktopAccessor.dll` next to the executable for Windows 11 native virtual desktops).
