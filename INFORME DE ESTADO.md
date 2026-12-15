# Informe de revisión — Errores y mejoras pendientes

**Ámbito**: excluye cualquier incidencia asociada a `dexpot.cpp` / `dexpot.h`. Cubre `AppState`, `ConfigDialogs`, `ExplorerEngine`, `SettingsManager`, `DesktopBackend`, `main.cpp` y `ExplorerRouter.rc`. Las incidencias se ordenan por gravedad/impacto dentro de cada bloque; la tabla final consolida el orden global recomendado.

---

## 1. Correcciones de estabilidad y corrección funcional

### 1.4. Bucle potencial en `OnSetStringOption` al reescribir hacia Dexpot

**Descripción**  
`OnSetStringOption` (main.cpp) invoca `SettingsManager::SavePluginSettings()` cuando el valor recibido de Dexpot contiene reglas. `SavePluginSettings()` escribe en el Registro de Dexpot vía `SetOptionValue(OPT_RULES_STRING, ...)`. Si Dexpot notifica aunque el valor sea equivalente (reformateo del separador, ordenación o serialización), se produce un ping-pong de `WM_COPYDATA` entre plugin y Dexpot que consume CPU y degrada la UI.

**Soluciones propuestas**
1. Añadir parámetro `bool skipDexpotWrite` a `SavePluginSettings` y llamar con `true` desde `OnSetStringOption` (solo guardar en `.ini`).
2. Comparar el valor entrante con `SerializeRules()` antes de guardar y omitir la escritura si coincide.
3. Añadir un flag estático `s_IsWritingFromDexpot` y suprimir la reescritura mientras esté activo.

**Recomendación**  
Opción 1 combinada con opción 2. La opción 1 elimina el bucle de raíz; la opción 2 evita escrituras innecesarias al `.ini` en cada notificación redundante. La opción 3 es frágil ante reentrancia.

**Tareas**
- Refactorizar `SettingsManager::SavePluginSettings(bool skipDexpotWrite = false)` para separar la escritura en `.ini` de la escritura en Dexpot.
- En `OnSetStringOption`, invocar `SavePluginSettings(true)` tras `DeserializeRules`.
- Antes de invocar `SavePluginSettings(true)`, comparar `Value` con `SerializeRules()` y saltar la escritura si son equivalentes.

**Ficheros a modificar**: `main.cpp`, `SettingsManager.h`, `SettingsManager.cpp`.

---

### 1.5. Descarga del DLL sin verificación de integridad

**Descripción**  
`WinNativeBackend::DownloadLatestDll` (DesktopBackend.h) descarga `VirtualDesktopAccessor.dll` desde GitHub sin verificar hash ni firma. El parseo del JSON de la API de GitHub mediante `json.find("VirtualDesktopAccessor.dll\"")` es frágil: coincide con la primera aparición del literal en el documento, que puede ser la descripción del release en lugar de la URL de descarga. La conversión `std::wstring wUrl(downloadUrl.begin(), downloadUrl.end())` es incorrecta (cast `char→wchar_t`, no conversión de codificación).

**Soluciones propuestas**
1. Verificar el hash SHA-256 del DLL descargado contra un valor esperado embebido en tiempo de compilación.
2. Verificar la firma Authenticode del DLL con `WinVerifyTrust` tras la descarga.
3. Sustituir el parseo artesanal del JSON por `nlohmann::json` (header-only) y localizar el asset mediante `assets[].browser_download_url`.
4. Usar `MultiByteToWideChar(CP_UTF8, ...)` para la conversión de URL.

**Recomendación**  
Combinación 3 + 4 + 1. El parseo con JSON elimina la fragilidad; la conversión correcta elimina el bug de encoding; la verificación de hash es la opción más simple y suficiente para garantizar integridad sin depender de la cadena de certificados del publicador. La firma Authenticode (opción 2) es más robusta pero añade dependencia de `wintrust.lib` y de la validez del certificado; puede posponerse.

**Tareas**
- Añadir `nlohmann::json` (single-header) al proyecto.
- Reescribir `DownloadLatestDll` para parsear el JSON de la API, localizar `assets[].browser_download_url` que termine en `VirtualDesktopAccessor.dll`, y usar `MultiByteToWideChar(CP_UTF8, ...)` en la conversión.
- Embeber el SHA-256 esperado de la release actual y verificar el hash del fichero descargado antes de `LoadLibrary`. Si falla, abortar la carga y registrar el error.

**Ficheros a modificar**: `DesktopBackend.h` (y añadir `nlohmann/json.hpp` como dependencia nueva).

---

### 1.6. Carácter `;` en patrones rompe la serialización

**Descripción**  
`SerializeRules`, `DeserializeRules`, `FormatRulesBlock` y `ParseRulesBlock` (SettingsManager.cpp) usan `;` como separador de reglas y `|` como separador de campos. Un patrón regex que contenga `;` (legal en rutas Windows: `C:\Foo;Bar`) se parte en dos reglas inválidas al deserializar. El carácter `|` no se rompe porque solo se parte en las dos primeras apariciones; `;` sí.

**Soluciones propuestas**
1. Escapar `;` en el patrón al serializar (p. ej. `\;`) y desescaparlo al parsear.
2. Cambiar el formato de serialización a JSON.
3. Añadir un campo de longitud o un delimitador robusto (p. ej. `\x1F`).

**Recomendación**  
Opción 1. Es el cambio mínimo, mantiene el formato legible y es retrocompatible si se maneja el escape de forma que los patrones sin `;` no cambien. La opción 2 es más limpia pero rompe el formato existente y complica la compatibilidad con el `.ini` de Dexpot. La opción 3 usa caracteres de control poco visibles y dificulta la edición manual.

**Tareas**
- Añadir funciones `EscapeSemicolons` / `UnescapeSemicolons` en `SettingsManager`.
- Aplicar el escape en `SerializeRules` y `FormatRulesBlock` al escribir el patrón.
- Aplicar el unescape en `DeserializeRules` y `ParseRulesBlock` al leer el patrón.
- Añadir tests unitarios con patrones que contengan `;`, `|` y combinaciones.

**Ficheros a modificar**: `SettingsManager.h`, `SettingsManager.cpp`.

---

## 2. Concurrencia

### 2.1. `RoutingRule::GetCompiledRegex` no es thread-safe

**Descripción**  
`compiledRx` (`std::shared_ptr<tregex>`) y `compileFailed` (`bool`) se leen y escriben sin sincronización en `GetCompiledRegex()` (AppState.h). Aunque hoy el monitor COM no toca reglas (solo `ScanOpenExplorers` en hilo UI), `ProcessExplorers` se invoca desde `WM_TIMER` (hilo UI) y desde `OnHotkey` (hilo UI). Si en el futuro se mueve la evaluación a un worker (recomendado en 3.8), esta falta de sincronización se convierte en UB.

**Soluciones propuestas**
1. Compilar la regex *eager* al crear/actualizar la regla y eliminar el lazy cache.
2. Proteger el acceso con `std::call_once` o `std::mutex`.
3. Usar `std::atomic<std::shared_ptr<tregex>>` (C++20).

**Recomendación**  
Opción 1. Es la más simple, elimina la clase entera de bugs y no tiene coste de sincronización. La compilación se hace una vez en los puntos de creación (`IDC_BTN_ADD`, `-add`, `DeserializeRules`, `ParseRulesBlock`, `CreateSessionSnapshot`). La opción 2 introduce lock en una ruta caliente. La opción 3 requiere C++20.

**Tareas**
- Cambiar el campo `compiledRx` a `std::shared_ptr<const tregex>` inicializado en el constructor de copia/movimiento o mediante un método `Compile()` explícito.
- Eliminar `GetCompiledRegex()` y sustituirlo por un acceso directo al miembro (`rule.compiledRx`).
- En todos los puntos de creación de `RoutingRule`, invocar `rule.Compile()` (o asignar `compiledRx = std::make_shared<tregex>(pattern, icase)` capturando `std::regex_error`).
- Ajustar `InvalidateRegexCache()` para recompilar o eliminar el método si se usa `Compile()`.

**Ficheros a modificar**: `AppState.h` (struct `RoutingRule`), `SettingsManager.cpp` (`DeserializeRules`, `ParseRulesBlock`, `CreateSessionSnapshot`), `ConfigDialogs.cpp` (`IDC_BTN_ADD` y cualquier otro punto que cree reglas), `main.cpp` (`-add`), `ExplorerEngine.cpp` (lectura de `compiledRx` en `EvaluateRoutingTargets`).

---

### 2.2. Reutilización del handle de evento en `StartEventMonitor` tras timeout

**Descripción**  
`StartEventMonitor` (ExplorerEngine.cpp) hace `WaitForSingleObject(s_hMonitorReadyEvt, 5000)` y luego `CloseHandle(evt)`. Si el hilo monitor arranca tarde (bajo carga), su `SetEvent(s_hMonitorReadyEvt)` se ejecuta sobre un handle ya cerrado que el SO puede haber reutilizado para otro objeto, señalizando el objeto equivocado.

**Soluciones propuestas**
1. No cerrar el evento hasta que el hilo lo haya señalizado; usar `WaitForSingleObject` sobre el hilo con timeout y comprobar `s_MonitorStartedOk`.
2. Usar `std::promise<bool>` / `std::future<bool>` con `wait_for`.
3. Usar un flag atómico + `WaitForSingleObject` sobre el hilo.

**Recomendación**  
Opción 2. Es la más limpia en C++ moderno, elimina el handle manual y el timeout se maneja con `future.wait_for`. La opción 1 es válida pero requiere manejar el caso de timeout sin cerrar el handle (lo que complica la limpieza). La opción 3 es similar a la 1 pero más verbosa.

**Tareas**
- Sustituir `s_hMonitorReadyEvt` por un `std::promise<bool>` miembro estático y su `std::future` asociado.
- En `MonitorThreadProc`, invocar `promise.set_value(true/false)` antes de retornar.
- En `StartEventMonitor`, hacer `future.wait_for(std::chrono::seconds(5))` y comprobar el valor.
- Eliminar `CreateEvent`/`CloseHandle` del flujo.

**Ficheros a modificar**: `ExplorerEngine.h`, `ExplorerEngine.cpp`.

---

### 2.3. `StopEventMonitor` deja el hilo vivo si el timeout expira

**Descripción**  
`StopEventMonitor` hace `PostThreadMessage(s_dwMonitorTid, WM_QUIT, 0, 0)` y `WaitForSingleObject(s_hMonitorThread, 5000)`. Si el timeout expira, cierra el handle del hilo y el hilo sigue corriendo hasta que el proceso muere. Además, `PostThreadMessage` falla si el hilo aún no ha creado su cola de mensajes (p. ej. está en `CoCreateInstance`).

**Soluciones propuestas**
1. Usar `MsgWaitForMultipleObjects` en el bucle del monitor con un evento de parada, en lugar de `GetMessage` bloqueante.
2. Reintentar `PostThreadMessage` con backoff hasta que tenga éxito.
3. Terminar el hilo con `TerminateThread` (no recomendado: no libera recursos COM).

**Recomendación**  
Opción 1. Es la única que garantiza parada limpia y determinista. `MsgWaitForMultipleObjects` permite esperar simultáneamente mensajes y el evento de parada. La opción 3 es peligrosa (no ejecuta `CoUninitialize`, deja el DLL COM cargado).

**Tareas**
- Añadir un `HANDLE s_hStopEvent` (manual-reset) creado en `StartEventMonitor` y cerrado en `StopEventMonitor`.
- Sustituir el bucle `while (GetMessage(&msg, NULL, 0, 0) > 0)` por un bucle con `MsgWaitForMultipleObjects(1, &s_hStopEvent, FALSE, INFINITE, QS_ALLINPUT)`.
- En `StopEventMonitor`, hacer `SetEvent(s_hStopEvent)`, `WaitForSingleObject(s_hMonitorThread, 5000)`, y cerrar el handle del hilo solo si terminó.
- Si el timeout expira en `StopEventMonitor`, registrar advertencia y no cerrar el handle hasta el cierre del proceso.

**Ficheros a modificar**: `ExplorerEngine.h`, `ExplorerEngine.cpp`.

---

### 2.4. Pérdida de la subclase de la ventana de callback tras reconexión con Dexpot

**Descripción**  
El camino `WM_DESTROY` → `Disconnect()` → `Connect()` recrea la ventana de callback sin reinstalar la subclase `DexpotCallbackSubclassProc` (main.cpp). `s_OrigDexpotCallbackProc` queda apuntando al `WNDPROC` original, pero la subclase no se reinstala, por lo que se pierde la sincronización de idioma por `DEX_DEXPOTSETTINGSCHANGED`.

**Soluciones propuestas**
1. Añadir un método virtual `OnConnected()` en `DexpotEventHandler` que se invoque tras `Connect()` exitoso, y reinstalar la subclase ahí.
2. Reinstalar la subclase en `OnLoad` y en `DEX_DEXPOTSETTINGSCHANGED` si `s_OrigDexpotCallbackProc == NULL`.
3. En `DexpotCallbackSubclassProc`, detectar que la ventana es distinta de la registrada y reinstalar.

**Recomendación**  
Opción 1. Es la más limpia y desacopla la lógica de subclase de la lógica de reconexión. Requiere tocar `dexpot.h` (fuera de ámbito), pero el gancho está en `dexpot.h`. Como alternativa que respeta la restricción de no tocar `dexpot.*`, la opción 2 es suficiente si se hace en `OnLoad` (que ya se invoca tras `Connect`).

**Tareas**
- Si se respeta la restricción de no tocar `dexpot.*`: en `ExplorerRouterHandler::OnLoad`, comprobar `if (!s_OrigDexpotCallbackProc && g_pDexpot->GetCallbackWindow())` y reinstalar la subclase.
- Si se permite tocar `dexpot.h`: añadir `virtual VOID OnConnected() {}` a `DexpotEventHandler` e invocarlo desde `Dexpot::Connect()` tras `Connected = PluginID > 0`.
- En `ExplorerRouterHandler`, implementar `OnConnected()` con la lógica de instalación de subclase (extraída de `OnLoad`).

**Ficheros a modificar**: `main.cpp` (ruta respetando la restricción). Alternativa si se permite tocar `dexpot.*`: `dexpot.h`, `dexpot.cpp`, `main.cpp`.

---

### 2.5. Crecimiento sin cota de `s_GroupMoveCooldown`

**Descripción**  
`s_GroupMoveCooldown` (`std::map<HANDLE, DWORD>` en ExplorerEngine.cpp) añade una entrada por cada grupo Groupy movido. Solo se borra al consultar un grupo cuyo cooldown haya expirado. Los grupos cerrados nunca se consultan, por lo que sus entradas permanecen indefinidamente.

**Soluciones propuestas**
1. Limpiar entradas expiradas en cada `ProcessExplorers` (p. ej. `GetTickCount() - t > 60s`).
2. Limpiar en `OnWindowDestroyed` cuando el HWND pertenezca a un grupo (requiere lookup inverso).
3. Usar una cola circular o `std::unordered_map` con limpieza periódica por timer.

**Recomendación**  
Opción 1. Es la más simple, no requiere lookup inverso y el coste es O(N) sobre un mapa pequeño. La opción 2 es más precisa pero requiere mantener un mapa inverso HWND→HANDLE. La opción 3 añade complejidad innecesaria.

**Tareas**
- Al inicio de `ProcessExplorers` (o al final, tras el movimiento), iterar `s_GroupMoveCooldown` y borrar entradas con `GetTickCount() - it->second > 60000`.
- Opcionalmente, exponer un contador de entradas en el log de depuración para detectar crecimiento anómalo.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

## 3. Rendimiento

### 3.1. Recompilación de regex en cada fila pintada (`EvaluateTabPreviewState`)

**Descripción**  
`EvaluateTabPreviewState` (ConfigDialogs.cpp) compila una `tregex liveRx(editBuf, icase)` en cada llamada. Se invoca desde `NM_CUSTOMDRAW` para cada fila visible en cada repintado. Con scroll o hover, son miles de compilaciones por segundo (10–100 µs cada una con `std::regex` en MSVC).

**Soluciones propuestas**
1. Cachear la regex compilada en una variable estática (`s_LiveRx`) e invalidarla solo en `EN_CHANGE` de `IDC_EDIT_PATTERN`.
2. Precompilar en el manejador de `EN_CHANGE` y almacenar en una variable de estado del diálogo.
3. Reemplazar `std::regex` por una implementación más rápida (RE2; `std::regex_constants::optimize` no ayuda en MSVC).

**Recomendación**  
Opción 1. Es el cambio mínimo, con impacto máximo en rendimiento. La opción 2 es equivalente pero requiere más disciplina de estado. La opción 3 es una decisión mayor que no aporta valor sin cambiar también el resto de regex del proyecto.

**Tareas**
- Añadir una variable estática `s_LiveRx` (`std::shared_ptr<tregex>`) en el namespace anónimo de `ConfigDialogs.cpp`.
- En `EvaluateTabPreviewState`, usar `s_LiveRx` en lugar de compilar en cada llamada.
- En `IDC_EDIT_PATTERN` (`EN_CHANGE`), recompilar `s_LiveRx` y, si falla, ponerlo a `NULL`.
- En `ExitRuleEditMode` y al cerrar el diálogo, resetear `s_LiveRx`.

**Ficheros a modificar**: `ConfigDialogs.cpp`.

---

### 3.2. Regex dentro del comparador de `std::sort` (`CompareCapturedTabs`)

**Descripción**  
`CompareCapturedTabs` invoca `GetTabEvaluationRank`, que itera todas las reglas y hace `std::regex_search` por cada una. El comparador se llama O(N log N) veces, resultando en O(N log N × R) ejecuciones de regex por cada refresco. Con 50 pestañas y 30 reglas ≈ 9.000 `regex_search` por refresco.

**Soluciones propuestas**
1. Precalcular `rank` para cada `ExplorerTabInfo` una vez antes de ordenar (añadir campo `previewRank`) y que el comparador solo lea enteros.
2. Ordenar en una copia con `std::vector<std::pair<int, size_t>>` y aplicar el orden a `g_CapturedTabs`.
3. Cachear el ranking entre refrescos si las reglas y las rutas no han cambiado.

**Recomendación**  
Opción 1. Es la más simple, con impacto máximo. La opción 2 es equivalente pero requiere un vector auxiliar. La opción 3 añade estado de cache y no aporta beneficio significativo sobre la 1.

**Tareas**
- Añadir campo `int previewRank = 999999;` a `ExplorerTabInfo`.
- Antes de invocar `std::sort` en `PopulateCaptureListView`, iterar `g_CapturedTabs` y asignar `previewRank = GetTabEvaluationRank(tab, hasLiveEdit)`.
- En `CompareCapturedTabs`, comparar `a.previewRank` y `b.previewRank` en lugar de invocar `GetTabEvaluationRank`.
- Si el sort activo cambia (`IsPreviewSortActive`), invalidar los `previewRank` antes de recalcular.

**Ficheros a modificar**: `AppState.h` (struct `ExplorerTabInfo`), `ConfigDialogs.cpp` (`CompareCapturedTabs`, `PopulateCaptureListView`, `GetTabEvaluationRank`).

---

### 3.3. `FindDesktopOfWindow` con coste O(N × D) de IPC

**Descripción**  
`FindDesktopOfWindow` (AppState.cpp) itera todos los escritorios y llama `GetWindowsOnDesktop` en cada uno, devolviendo `SendMessage(WM_COPYDATA)` por escritorio. `ScanOpenExplorers` llama `FindDesktopOfWindow` por cada ventana. Con 50 ventanas y 4 escritorios, son 200 `SendMessage` por escaneo.

**Soluciones propuestas**
1. Construir un `std::unordered_map<HWND, int>` iterando los escritorios una sola vez y hacer lookup O(1) por ventana.
2. Usar `g_WinBackend.GetWindowDesktop()` (O(1) por ventana) cuando esté disponible; solo recurrir al mapa para el modo Dexpot.
3. Usar el mapa solo en modo Dexpot, y `GetWindowDesktop()` en standalone.

**Recomendación**  
Opción 1 combinada con 3: construir el mapa una vez por escaneo y usarlo en modo Dexpot; en standalone, usar `GetWindowDesktop()` directamente (que ya es O(1)). La opción 2 sola no cubre Dexpot.

**Tareas**
- Añadir un parámetro opcional `const std::unordered_map<HWND, int>* pMap` a `FindDesktopOfWindow`, o crear una función `BuildDesktopWindowMap()` que devuelva el mapa.
- En `ScanOpenExplorers`, construir el mapa una vez (modo Dexpot) y pasarlo a `FindDesktopOfWindow`.
- En modo standalone, mantener el uso directo de `GetWindowDesktop()`.

**Ficheros a modificar**: `AppState.h`, `AppState.cpp`, `ExplorerEngine.h`, `ExplorerEngine.cpp`.

---

### 3.4. `IsExplorerProcess` abre el proceso por cada ventana

**Descripción**  
`IsExplorerProcess` (ExplorerEngine.cpp) invoca `OpenProcess` + `QueryFullProcessImageName` por cada HWND. Se llama desde `ScanOpenExplorers` y `SyncAllWindows`. Con 50 ventanas, son 50 llamadas a kernel, y además puede fallar con `ERROR_ACCESS_DENIED` con Explorer elevado.

**Soluciones propuestas**
1. Una sola `CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS)` por escaneo, construir `std::unordered_set<DWORD>` de PIDs de `explorer.exe`, y luego `GetWindowThreadProcessId` + lookup.
2. Cachear el resultado por PID (si se ve el mismo PID repetidamente, no reabrir).
3. Combinar 1 y 2: snapshot al inicio, y cache por PID durante la sesión.

**Recomendación**  
Opción 1. El snapshot de procesos es rápido y lineal, y elimina la necesidad de `OpenProcess` (que puede fallar). La opción 2 añade estado de cache con riesgo de obsolescencia (un PID de Explorer puede morir y reutilizarse). La opción 3 es robusta pero innecesaria si el escaneo es completo.

**Tareas**
- Crear una función `BuildExplorerPidSet()` que llame `CreateToolhelp32Snapshot` y devuelva `std::unordered_set<DWORD>` de PIDs de `explorer.exe`.
- En `ScanOpenExplorers` y `SyncAllWindows`, construir el set al inicio y pasarlo a las funciones que lo necesiten.
- Sustituir `IsExplorerProcess(hwnd)` por `pidSet.count(pid)` donde `pid` proviene de `GetWindowThreadProcessId`.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

### 3.5. `WriteDebugLog` con I/O por línea y sin sincronización

**Descripción**  
`WriteDebugLog` (AppState.cpp) hace `CreateFile` + `WriteFile` + `CloseHandle` por cada llamada, además de `GetFileAttributesEx` para rotación. Con `g_LogEnabled = true` por defecto y el monitor COM activo, esto es un cuello de botella real y no es thread-safe (dos hilos pueden entrelazar escrituras y corromper líneas).

**Soluciones propuestas**
1. Handle persistente abierto, protegido por `std::mutex`, con rotación por contador de bytes en memoria.
2. Buffer en memoria (ring buffer) con flush por timer o por número de líneas.
3. Log asíncrono con una cola y un worker thread dedicado.

**Recomendación**  
Opción 1. Es el cambio mínimo con impacto significativo. La opción 2 es útil si el volumen de log es muy alto. La opción 3 añade un hilo y complejidad para un beneficio marginal en este caso.

**Tareas**
- Añadir un `HANDLE s_hLogFile` estático y un `std::mutex s_logMutex` en el namespace anónimo de `AppState.cpp`.
- En `WriteDebugLog`, adquirir el mutex, escribir en el handle persistente (abriéndolo en la primera llamada si es NULL), y soltarlo.
- Mantener un contador `s_logBytesWritten` y, al superar 512 KB, cerrar el handle, renombrar el fichero con `.old`, y reabrir.
- En el cierre del proceso (o en `CleanupPluginIcons` si se llama al final), cerrar el handle.

**Ficheros a modificar**: `AppState.h`, `AppState.cpp`.

---

### 3.6. `IsGroupyActive` con coste elevado y llamadas frecuentes

**Descripción**  
`IsGroupyActive` (AppState.cpp) ejecuta `OpenSCManager` + `OpenService` + `QueryServiceStatus` + `CreateToolhelp32Snapshot` (itera todos los procesos) + `EnumWindows` con `GetProp`. Se invoca en `ApplyDialogLanguage` y `UpdateControlTooltip`.

**Soluciones propuestas**
1. Cachear el resultado con TTL (p. ej. 2 s) y refrescar solo si ha expirado.
2. Invalidar solo en eventos de Groupy (registrar `RegisterWaitForSingleObject` sobre el proceso `GroupyCtrl.exe`).
3. Reducir `IsGroupyActive` a una sola capa (servicio o proceso, no ambos).

**Recomendación**  
Opción 1 combinada con 3. El TTL de 2 s es suficiente para la UI y elimina la mayor parte de llamadas. La opción 2 es más precisa pero requiere monitoreo del proceso, que añade complejidad. La opción 3 reduce el coste por llamada pero no elimina la frecuencia.

**Tareas**
- Añadir variables estáticas `s_GroupyLastCheck` (`DWORD`) y `s_GroupyLastResult` (`bool`) en `AppState.cpp`.
- En `IsGroupyActive`, si `GetTickCount() - s_GroupyLastCheck < 2000`, devolver `s_GroupyLastResult` sin recalcular.
- Opcionalmente, usar `RegisterWaitForSingleObject` sobre `GroupyCtrl.exe` y marcar el cache como inválido cuando el proceso termine.

**Ficheros a modificar**: `AppState.h`, `AppState.cpp`.

---

### 3.7. `GetDexpotDesktopName` con IPC por cada fila y cada combo

**Descripción**  
`GetDexpotDesktopName` (AppState.cpp) se invoca desde `RefreshRulesList` (por regla), `ApplyDialogLanguage` (por escritorio) y `PopulateCaptureListView` (por tab). Cada llamada hace `SendMessage` a Dexpot o llamada al DLL. Con 20 reglas + 30 tabs, son 50 IPC por refresco.

**Soluciones propuestas**
1. Cachear `std::vector<tstring> g_DesktopNames` y refrescar solo con `DEX_DESKTOPCOUNTCHANGED` o `DEX_DESKTOPCONFIGURATIONCHANGED`.
2. Cachear por escritorio individualmente (mapa `int → tstring`).
3. Cachear en la función con TTL.

**Recomendación**  
Opción 1. Es la más completa: el número de escritorios cambia poco y los eventos del SDK ya notifican los cambios relevantes. La opción 2 es equivalente pero con granularidad innecesaria. La opción 3 introduce estado temporal que puede quedar obsoleto.

**Tareas**
- Añadir `std::vector<tstring> g_DesktopNames` en `AppState`.
- Implementar `RefreshDesktopNamesCache()` que itere 1..`GetTotalDesktops()` y rellene el vector.
- Invocar `RefreshDesktopNamesCache()` en `OnDesktopCountChanged` y en `OnLoad` (tras conectar).
- Modificar `GetDexpotDesktopName` para leer del cache (con fallback a la llamada original si el cache está vacío o el índice está fuera de rango).

**Ficheros a modificar**: `AppState.h`, `AppState.cpp`, `main.cpp` (añadir/ampliar `OnDesktopCountChanged` en `ExplorerRouterHandler`, e invocar la carga inicial desde `OnLoad`).

---

### 3.8. `ProcessExplorers` síncrono en el hilo UI

**Descripción**  
`ProcessExplorers` (ExplorerEngine.cpp) hace COM (`CoCreateInstance(IShellWindows)`), IPC a Dexpot, `WNetGetUniversalName` (posible round-trip de red) y `OpenProcess`. Se invoca desde `IDC_BTN_APPLY`, `WM_TIMER` de debounce, `OnHotkey` y `OnWindowCreated` (vía debounce). Con muchas ventanas puede bloquear la UI cientos de milisegundos.

**Soluciones propuestas**
1. Mover la evaluación a un worker thread con su propio `CoInitializeEx(COINIT_APARTMENTTHREADED)` y publicar el resultado al hilo UI vía `PostMessage`.
2. Mantener el hilo UI pero reducir el coste con las mejoras de 3.1–3.7.
3. Usar `std::async` con `std::launch::async` para la parte de escaneo COM y hacer el movimiento en el hilo UI.

**Recomendación**  
Opción 1. Es la única que elimina el bloqueo de UI de forma estructural. La opción 3 es un híbrido que complica la gestión de estado compartido sin resolver el problema de fondo. La opción 2 es complementaria pero no suficiente.

**Tareas**
- Crear un worker thread dedicado en `ExplorerEngine` con `CoInitializeEx(COINIT_APARTMENTTHREADED)`.
- Encolar peticiones de evaluación en una cola thread-safe (`std::mutex` + `std::condition_variable`).
- El worker ejecuta `ScanOpenExplorers` y `EvaluateRoutingTargets` (sin tocar el estado de UI) y publica un `std::shared_ptr<const ScanResult>` en un estado atómico.
- El hilo UI (en `WM_EXPLORER_EVENT_DETECTED` o en un mensaje dedicado) lee el resultado y ejecuta los movimientos.
- Los movimientos (`MoveWindow`, `SwitchDesktop`, `SetForegroundWindow`) permanecen en el hilo UI para respetar las reglas de COM y ventanas.

**Ficheros a modificar**: `ExplorerEngine.h`, `ExplorerEngine.cpp`, `main.cpp` (mensaje dedicado en `MsgWndProc` para recibir el resultado del worker; adaptar `OnHotkey`/`OnWindowCreated`/`IDM_TRAY_APPLY` si cambia la firma), `ConfigDialogs.cpp` (`IDC_BTN_APPLY`, si cambia la firma de `ProcessExplorers`).

---

### 3.9. `ScheduleEvaluation` con debounce puro (inanición)

**Descripción**  
`ScheduleEvaluation` (main.cpp) usa `SetTimer` con el mismo ID, reiniciándolo en cada evento. Si los eventos llegan cada 149 ms y el debounce es 150 ms, el timer nunca dispara (inanición).

**Soluciones propuestas**
1. Debounce con espera máxima: si el timer ya está armado, no reiniciarlo; dejar que dispare y, si llegaron más eventos, rearmarlo.
2. Usar un flag atómico `pending` y un timer de un solo disparo que se rearma solo si `pending` está activo al dispararse.
3. Implementar debounce con `std::chrono::steady_clock` en un worker.

**Recomendación**  
Opción 2. Es simple y elimina la inanición. La opción 1 es equivalente pero requiere lógica adicional para gestionar "ya armado". La opción 3 introduce un hilo innecesario.

**Tareas**
- Añadir `std::atomic<bool> s_EvalPending` y `std::atomic<bool> s_TimerArmed` en el namespace anónimo de `main.cpp`.
- En `ScheduleEvaluation`, si `s_TimerArmed` es `true`, marcar `s_EvalPending = true` y retornar. Si es `false`, armar el timer y marcar `s_TimerArmed = true`.
- En `WM_TIMER` (TIMER_DEBOUNCE), resetear `s_TimerArmed = false`; si `s_EvalPending` es `true`, resetearlo y reprogramar; si no, ejecutar la evaluación.

**Ficheros a modificar**: `main.cpp`.

---

### 3.10. `GetTotalDesktops` y `GetCurrentActiveDesktop` en bucles calientes

**Descripción**  
`GetTotalDesktops` y `GetCurrentActiveDesktop` (AppState.cpp) hacen `SendMessage` a Dexpot o llamada al DLL. Se invocan en `RefreshRulesList`, `ApplyDialogLanguage`, `EvaluateRoutingTargets` y `FindDesktopOfWindow` (indirectamente).

**Soluciones propuestas**
1. Cachear `g_CachedDesktopCount` y `g_CachedCurrentDesktop`, actualizados por eventos del SDK (`OnDesktopCountChanged`, `OnSwitched`) y por el watchdog.
2. Cachear con TTL.
3. Pasar los valores como parámetros en las funciones calientes.

**Recomendación**  
Opción 1. Es la más coherente con el resto de la arquitectura (eventos del SDK). La opción 2 introduce estado temporal. La opción 3 requiere refactorizar todas las firmas.

**Tareas**
- Añadir `int g_CachedDesktopCount` y `int g_CachedCurrentDesktop` en `AppState`.
- Implementar `RefreshDesktopCountCache()` y `RefreshCurrentDesktopCache()`.
- En `OnDesktopCountChanged` (main.cpp), invocar `RefreshDesktopCountCache()`.
- En `OnSwitched` (o en el watchdog cada 2 s), invocar `RefreshCurrentDesktopCache()`.
- Modificar `GetTotalDesktops` y `GetCurrentActiveDesktop` para devolver el cache si está inicializado; si no, calcular y cachear.

**Ficheros a modificar**: `AppState.h`, `AppState.cpp`, `main.cpp` (añadir `OnDesktopCountChanged` y `OnSwitched` en `ExplorerRouterHandler`; ampliar el watchdog para refrescar `g_CachedCurrentDesktop`).

---

### 3.11. `ScanOpenExplorers` crea un `IShellWindows` nuevo en cada llamada

**Descripción**  
`ScanOpenExplorers` (ExplorerEngine.cpp) hace `CoCreateInstance(CLSID_ShellWindows, ...)` en cada llamada, mientras `ShellMonitorSink` mantiene ya uno vivo.

**Soluciones propuestas**
1. Compartir el `IShellWindows` del monitor (con `AddRef`/`Release` y sincronización).
2. Cachear una instancia en el hilo UI y reutilizarla entre llamadas (con invalidación en caso de fallo COM).
3. Reutilizar la instancia del monitor mediante un método público en `ExplorerEngine`.

**Recomendación**  
Opción 2. Es la más simple y no requiere tocar el monitor. La opción 1 requiere sincronización entre hilos y complica el ciclo de vida. La opción 3 es equivalente a la 1 pero con API pública.

**Tareas**
- Añadir una variable estática `IShellWindows* s_pCachedShellWindows` en ExplorerEngine.cpp, protegida por el hilo UI (no requiere mutex si se usa solo desde el hilo UI).
- En `ScanOpenExplorers`, si `s_pCachedShellWindows` es válido, usarlo; si no, crear una instancia y cachearla.
- Si `get_Count` falla (COM desconectado), liberar y recrear en la siguiente llamada.
- En el cierre del proceso, liberar `s_pCachedShellWindows`.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

### 3.12. `SyncAllWindows` con escaneo completo en cada evento

**Descripción**  
`ShellMonitorSink::SyncAllWindows` (ExplorerEngine.cpp) recorre todas las ventanas en cada evento `WINDOWREGISTERED` o `WINDOWREVOKED`. Con muchas pestañas y actividad, es O(N²).

**Soluciones propuestas**
1. En `WINDOWREGISTERED`, añadir solo el nuevo (el `IDispatch` viene en `lParam` del evento); en `WINDOWREVOKED`, eliminar solo el que corresponde.
2. Diferenciar entre "sync incremental" y "sync completo" (solo completo al inicializar o tras pérdida de conexión COM).
3. Cachear el conjunto de HWND y comparar con el nuevo conjunto.

**Recomendación**  
Opción 1 combinada con 2. La opción 1 reduce el coste drásticamente en el caso común. La opción 2 garantiza que el escaneo completo solo se haga cuando es necesario. La opción 3 añade estado adicional para un beneficio marginal.

**Tareas**
- En `Invoke` de `ShellMonitorSink`, para `DISPID_WINDOWREGISTERED`, extraer el `IDispatch` de `lParam` (según la firma del evento `DShellWindowsEvents`), hacer `QueryInterface` a `IWebBrowser2`, y añadir el sink solo para ese. Si no es posible extraerlo, caer al comportamiento actual (sync completo) pero registrando advertencia.
- Para `DISPID_WINDOWREVOKED`, eliminar el sink cuyo `IWebBrowser2` coincida con el `IDispatch` del evento (o marcar como pendiente de limpieza y limpiar en el siguiente `SyncAllWindows`).
- Añadir un método `SyncAllWindowsFull()` que haga el escaneo completo, invocado solo en `Initialize()` y tras pérdida de conexión COM.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

### 3.13. `ResolveToUniversalPath` con round-trip de red por cada ruta

**Descripción**  
`ResolveToUniversalPath` (ExplorerEngine.cpp) invoca `WNetGetUniversalName` por cada ruta. Para rutas locales es rápido, pero para rutas UNC puede hacer round-trip de red. Se invoca por cada ventana en `ScanOpenExplorers`.

**Soluciones propuestas**
1. Cachear por letra de unidad o por ruta; para rutas que ya empiezan por `\\`, saltarse la llamada.
2. Cachear el resultado en un `std::unordered_map<tstring, tstring>` con TTL.
3. Comprobar primero si la ruta es local (letra de unidad) y omitir la llamada si no es red.

**Recomendación**  
Opción 1. La comprobación `path.starts_with("\\\\")` es trivial y elimina el round-trip para rutas UNC (que ya están en formato universal). Para rutas con letra de unidad, el coste de `WNetGetUniversalName` es bajo (lookup local). La opción 2 añade cache con TTL innecesario.

**Tareas**
- En `ResolveToUniversalPath`, si `path[0] == '\\' && path[1] == '\\'`, retornar `path` sin invocar `WNetGetUniversalName`.
- Opcionalmente, cachear el resultado por letra de unidad (`DWORD` → `tstring`) para evitar repetir la llamada para la misma unidad.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

## 4. Control de instancias de ventanas de Explorer

### 4.1. `s_ClosingWindows` sin expiración por timestamp

**Descripción**  
`s_ClosingWindows` (`static std::set<HWND>` en `ProcessExplorers`) evita re-procesar ventanas con `WM_CLOSE` pendiente, pero solo se limpia cuando `IsWindow` devuelve `false`. Si Windows reutiliza un HWND (raro pero posible tras cerrar muchas ventanas), una ventana nueva podría heredar el HWND y ser ignorada.

**Soluciones propuestas**
1. Usar `std::unordered_map<HWND, DWORD>` con timestamp de cierre y expirar a los ~5 s.
2. Usar `std::set<HWND>` y limpiar en `OnWindowDestroyed` (hook de Dexpot).
3. Confiar en `IsWindow` y no añadir expiración.

**Recomendación**  
Opción 1. Es robusta frente a reutilización de HWND y no depende del hook de Dexpot (que puede no llegar en todos los casos). La opción 2 es más precisa pero requiere que el hook esté instalado. La opción 3 no resuelve el caso de reutilización.

**Tareas**
- Cambiar `s_ClosingWindows` a `std::unordered_map<HWND, DWORD>` con el timestamp de inserción.
- Al inicio de `ProcessExplorers`, limpiar entradas con `GetTickCount() - t > 5000` o con `!IsWindow(hwnd)`.
- En la inserción (tras `SendNotifyMessage(WM_CLOSE)`), usar `GetTickCount()` como timestamp.
- En las comprobaciones `if (s_ClosingWindows.count(h))`, usar `.find(h) != .end()`.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

### 4.2. `g_LastKnownPaths` reconstruido completo en cada evaluación

**Descripción**  
`g_LastKnownPaths` (`std::map<HWND, tstring>`) se reconstruye completo en cada `ProcessExplorers`. Es correcto y acotado, pero `std::map` es O(log N) y `tstring` como valor implica asignaciones. Además, el `return` temprano tras dedup salta la actualización del mapa; si no hay siguiente evento, el mapa queda obsoleto.

**Soluciones propuestas**
1. `std::unordered_map<HWND, tstring>` con `reserve()` y reestructurar para hacer `continue` en lugar de `return` tras dedup.
2. Mantener `std::map` pero actualizar antes del `return`.
3. Eliminar el mapa si solo se usa para deduplicar y usar `std::unordered_set<HWND>`.

**Recomendación**  
Opción 1. Es la más completa: mejora el rendimiento y corrige el bug de actualización. La opción 3 requeriría verificar si el mapa se usa para algo más (sí: `isPathChanged` en `g_LastKnownPaths`), por lo que no es viable sin refactorizar.

**Tareas**
- Cambiar `g_LastKnownPaths` a `std::unordered_map<HWND, tstring>` y llamar `reserve(tabs.size())` antes de reconstruir.
- En `ProcessExplorers`, tras la dedup, en lugar de `return;`, hacer `continue;` para procesar el resto de ventanas. Asegurar que el mapa se actualiza al final.
- Opcionalmente, mover la actualización del mapa a una función separada `UpdateLastKnownPaths(tabs)` invocada al inicio y al final.

**Ficheros a modificar**: `AppState.h`, `AppState.cpp`, `ExplorerEngine.cpp`.

---

### 4.3. `AssociateTabsWithGroupy` con `GetProp` por ventana sin chequeo previo

**Descripción**  
`AssociateTabsWithGroupy` invoca `GetProp(hWnd, "GP_LINK")` por cada ventana. Si Groupy no está instalado, se hace una llamada a kernel por ventana sin necesidad.

**Soluciones propuestas**
1. Saltar el bucle completo si `IsGroupyActive()` (cacheado) devuelve `false`.
2. Cachear el resultado de `GetProp` por HWND entre escaneos.
3. Combinar 1 y 2.

**Recomendación**  
Opción 1. Es la más simple y elimina la mayoría de llamadas en el caso común (Groupy no instalado). La opción 2 añade cache que puede quedar obsoleta. La opción 3 es robusta pero innecesaria.

**Tareas**
- En `AssociateTabsWithGroupy`, si `!IsGroupyActive()` (usando la versión cacheada de 3.6), retornar sin modificar `groupyLink`.
- Asegurar que los campos `groupyLink` y `groupyDisplayId` se inicializan a `NULL`/`0` en `ScanOpenExplorers` (ya ocurre) para que no queden valores obsoletos.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

### 4.4. `EvaluateRoutingTargets` con `GetSwitchingException` por ventana

**Descripción**  
`EvaluateRoutingTargets` invoca `GetSwitchingException(hWnd)` (IPC por ventana) para detectar ventanas sticky. Con 50 ventanas, son 50 `SendMessage`.

**Soluciones propuestas**
1. Cachear el resultado por HWND o usar `GetProp` propio si Dexpot expone algo equivalente.
2. Precalcular un mapa `HWND → bool isSticky` al inicio de `EvaluateRoutingTargets` con una sola pasada de `GetSwitchingException`.
3. Usar `GetSwitchingException` solo si `g_Rules` no está vacío y hay reglas que puedan aplicar.

**Recomendación**  
Opción 2. Es simple y elimina la llamada por ventana dentro del bucle de reglas. La opción 1 requiere que Dexpot exponga una propiedad (no garantizado). La opción 3 es complementaria.

**Tareas**
- Al inicio de `EvaluateRoutingTargets`, construir `std::unordered_map<HWND, bool> stickyMap` iterando `tabs` una sola vez y llamando `GetSwitchingException` por HWND.
- En el bucle por tab, usar `stickyMap[tab.hWnd]` en lugar de la llamada directa.
- Opcionalmente, saltar el precalculo si `g_Rules.empty()`.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

### 4.5. `ScanOpenExplorers` con filtro `IsHungAppWindow` sin timeout

**Descripción**  
`ScanOpenExplorers` filtra con `IsHungAppWindow(hWndExp)`. En una ventana colgada, esta llamada puede tardar. `ScanOpenExplorers` se invoca en rutas calientes (evento, debounce, hotkey).

**Soluciones propuestas**
1. Usar `SendMessageTimeout(hWnd, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 100, NULL)` con timeout de 100 ms.
2. Eliminar el filtro `IsHungAppWindow` y confiar en `IsWindow`.
3. Cachear el resultado de `IsHungAppWindow` por HWND.

**Recomendación**  
Opción 1. Es la más robusta: garantiza que una ventana colgada no bloquee el escaneo más de 100 ms. La opción 2 elimina la protección. La opción 3 añade cache con riesgo de obsolescencia.

**Tareas**
- Sustituir `!IsHungAppWindow(hWndExp)` por `SendMessageTimeout(hWndExp, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 100, NULL) != 0`.
- Aplicar el mismo cambio en `SyncAllWindows` y en cualquier otro punto que use `IsHungAppWindow`.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

### 4.6. `OnWindowCreated` no incluye `ExploreWClass`

**Descripción**  
`OnWindowCreated` (main.cpp) filtra solo `CabinetWClass`. En Windows 7/8 antiguos también existe `ExploreWClass` como ventana de Explorer.

**Soluciones propuestas**
1. Añadir `ExploreWClass` al filtro.
2. Ampliar el filtro a cualquier clase que pertenezca a un proceso Explorer (usando el set de PIDs de 3.4).

**Recomendación**  
Opción 1. Es la más simple y cubre el caso. La opción 2 requiere el set de PIDs y es más costosa en el hook de creación (que se invoca por cada ventana del sistema).

**Tareas**
- En `OnWindowCreated`, cambiar el filtro a `_tcscmp(cls, _T("CabinetWClass")) == 0 || _tcscmp(cls, _T("ExploreWClass")) == 0`.

**Ficheros a modificar**: `main.cpp`.

---

## 5. Mejoras menores

### 5.1. `ExplorerRouterHandler handler` como objeto de pila

**Descripción**  
`ExplorerRouterHandler handler;` es un objeto de pila en `_tWinMain` registrado con `g_pDexpot->RegisterEventHandler(&handler)`. Vive lo suficiente porque `_tWinMain` no retorna hasta el final, pero es frágil: cualquier refactor que mueva el handler a un `if` o a una función lo rompe.

**Soluciones propuestas**
1. Usar `std::unique_ptr<ExplorerRouterHandler>` o un `static`.
2. Mantener como está y documentar.

**Recomendación**  
Opción 1 con `std::unique_ptr`. Es simple y elimina el riesgo.

**Tareas**
- Sustituir `ExplorerRouterHandler handler;` por `auto handler = std::make_unique<ExplorerRouterHandler>();`.
- Registrar con `g_pDexpot->RegisterEventHandler(handler.get());`.
- Mantener `handler` vivo hasta el final de `_tWinMain` (ya ocurre).

**Ficheros a modificar**: `main.cpp`.

---

### 5.2. `CreateCallbackWindow` sin comprobación de `hWnd == NULL`

**Descripción**  
`CreateCallbackWindow` (dexpot.cpp, fuera de ámbito) no comprueba `hWnd == NULL` antes de `SetWindowLong`. Aunque `SetWindowLong(NULL, ...)` no crashea, ensucia. Como está en `dexpot.cpp`, se menciona solo para que el llamador en `main.cpp` pueda defenderse.

**Soluciones propuestas**
1. En `Connect()`, comprobar `hWndCallback == NULL` y abortar si es así.
2. En `CreateCallbackWindow` (requiere tocar dexpot.cpp), añadir `if (!hWnd) return NULL;`.

**Recomendación**  
Opción 1 si se respeta la restricción de no tocar `dexpot.*`. Opción 2 si se permite.

**Tareas**
- En `Dexpot::Connect` (o en `main.cpp` tras `Connect`), comprobar `if (!g_pDexpot->GetCallbackWindow()) { /* error */ }`.

**Ficheros a modificar**: `main.cpp` (ruta respetando la restricción). Alternativa si se permite tocar `dexpot.*`: `dexpot.cpp`.

---

### 5.3. `ApplyDialogLanguage` con doble populate inicial del combo

**Descripción**  
`ApplyDialogLanguage` hace `CB_RESETCONTENT` + re-`AddString` de todos los escritorios cada vez que se llama, incluido en `WM_INITDIALOG`. Doble populate inicial.

**Soluciones propuestas**
1. Mover el populate a `WM_INITDIALOG` una sola vez; en cambios de idioma solo actualizar textos.
2. Mantener como está (coste bajo, número de escritorios pequeño).

**Recomendación**  
Opción 1. Es simple y elimina trabajo redundante. La opción 2 es aceptable pero no óptima.

**Tareas**
- Extraer el populate del combo a una función `PopulateDesktopCombo(HWND hCombo)`.
- Invocar `PopulateDesktopCombo` solo en `WM_INITDIALOG`.
- En `ApplyDialogLanguage`, actualizar solo los textos de los ítems existentes (o reconstruir solo si el número de escritorios cambió).

**Ficheros a modificar**: `ConfigDialogs.cpp`.

---

### 5.4. `FindWindow` en `DexpotRunning` cada 2 s

**Descripción**  
`DexpotRunning` (dexpot.cpp, fuera de ámbito) invoca `FindWindow` cada vez que el watchdog la llama (cada 2 s). `FindWindow` es rápido pero no gratis.

**Soluciones propuestas**
1. Usar `GetWindowThreadProcessId` + `OpenProcess` + `WaitForSingleObject` sobre el proceso de Dexpot.
2. Cachear el resultado con TTL.

**Recomendación**  
Opción 1 si se permite tocar `dexpot.cpp`. Si no, opción 2 en `main.cpp` (cachear en el watchdog).

**Tareas**
- En `main.cpp` (watchdog), cachear el resultado de `DexpotRunning()` con TTL de 5 s.
- Opcionalmente, si se permite tocar `dexpot.cpp`, reemplazar `FindWindow` por `OpenProcess` + `WaitForSingleObject`.

**Ficheros a modificar**: `main.cpp` (ruta respetando la restricción). Alternativa si se permite tocar `dexpot.*`: `dexpot.cpp`.

---

### 5.5. Ejemplo de regex en `IDS_ABOUT_HELP_TEXT` mal escapado

**Descripción**  
En `.rc`, el ejemplo `^C:\\Projects\\Web` se convierte en `^C:\Projects\Web` tras el escape del RC, que es una regex inválida (backslashes sin escapar). El ejemplo debería ser `^C:\\\\Projects\\\\Web` en el `.rc` para mostrar `^C:\\Projects\\Web` al usuario.

**Soluciones propuestas**
1. Corregir el escape en el `.rc`.
2. Simplificar el ejemplo a una ruta sin backslashes (p. ej. `^/home/user/projects`).

**Recomendación**  
Opción 1. Es la más directa.

**Tareas**
- En `ExplorerRouter.rc`, cambiar `^C:\\Projects\\Web` por `^C:\\\\Projects\\\\Web` en ambas cadenas (`IDS_ABOUT_HELP_TEXT` y su versión inglesa).

**Ficheros a modificar**: `ExplorerRouter.rc`.

---

### 5.6. `ResolveToUniversalPath` con un solo reintento

**Descripción**  
`ResolveToUniversalPath` (ExplorerEngine.cpp) reintenta una vez con `ERROR_MORE_DATA`. Si el segundo buffer sigue siendo pequeño, falla silenciosamente.

**Soluciones propuestas**
1. Iterar hasta 3 veces con buffer creciente.
2. Usar un buffer más grande inicial (p. ej. 4096).

**Recomendación**  
Opción 1. Es robusta frente a rutas largas. La opción 2 es simple pero no garantiza éxito con rutas muy largas.

**Tareas**
- En `ResolveToUniversalPath`, cambiar el `if (res == ERROR_MORE_DATA)` por un bucle `while (res == ERROR_MORE_DATA && attempts < 3)`.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

### 5.7. `NormalizeExplorerUrlToPath` con buffer de `MAX_PATH * 2`

**Descripción**  
`NormalizeExplorerUrlToPath` (ExplorerEngine.cpp) usa `TCHAR szPath[MAX_PATH * 2]`. Para rutas largas (>520 chars) trunca.

**Soluciones propuestas**
1. Usar `MAX_PATH * 4` o `PATHCCH_MAX_CCH`.
2. Usar `std::vector<TCHAR>` dinámico.

**Recomendación**  
Opción 2. Es robusta frente a cualquier longitud y no depende de constantes mágicas.

**Tareas**
- En `NormalizeExplorerUrlToPath`, sustituir el array por `std::vector<TCHAR> szPath(4096, 0)` y ajustar `cchPath` en consecuencia.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

### 5.8. `WriteFullIniFile` en ANSI (pérdida de caracteres)

**Descripción**  
`WriteFullIniFile` (SettingsManager.cpp) escribe solo ANSI (CP_ACP). Rutas con caracteres no representables en la codepage del sistema (p. ej. cirílico en un Windows occidental) se pierden.

**Soluciones propuestas**
1. UTF-16LE con BOM (que `ReadFileTextNormalized` ya soporta) y `GetPrivateProfileStringW`.
2. UTF-8 con BOM.
3. Mantener ANSI y documentar la limitación.

**Recomendación**  
Opción 1. Es la más compatible con Windows moderno y con `ReadFileTextNormalized`. La opción 2 es más compacta pero `GetPrivateProfileString` no soporta UTF-8 sin BOM en todas las versiones. La opción 3 es aceptable si la compatibilidad con Dexpot lo requiere.

**Tareas**
- En `WriteFullIniFile`, escribir en UTF-16LE con BOM (`0xFF 0xFE`) y codificar el contenido como UTF-16LE directo (en modo UNICODE, `WriteFile` con `finalContent.c_str()`).
- Verificar que `GetPrivateProfileString` en Windows moderno lee UTF-16LE con BOM (sí lo hace).
- Documentar la limitación si se mantiene ANSI por compatibilidad con Dexpot.

**Ficheros a modificar**: `SettingsManager.cpp`.

---

### 5.9. `DeserializeRules` resetea `g_ActiveProfileIndex`

**Descripción**  
`DeserializeRules` (SettingsManager.cpp) resetea `g_ActiveProfileIndex = 0` aunque haya un snapshot activo. Si el usuario está en un snapshot y Dexpot envía las reglas del registro (que son las maestras), pierde el snapshot activo (aunque `g_Snapshots` se conserva).

**Soluciones propuestas**
1. Solo resetear si `g_ActiveProfileIndex == 0` o si explícitamente se pide.
2. Guardar el índice activo y restaurarlo tras `DeserializeRules` si el snapshot sigue existiendo.

**Recomendación**  
Opción 2. Es la más robusta: preserva el estado del usuario.

**Tareas**
- En `DeserializeRules`, guardar `int prevProfile = g_ActiveProfileIndex;` al inicio.
- Al final, si `prevProfile > 0 && prevProfile <= g_Snapshots.size()`, restaurar `g_ActiveProfileIndex = prevProfile` y `g_Rules = g_Snapshots[prevProfile - 1].rules`; si no, dejar el reset.

**Ficheros a modificar**: `SettingsManager.cpp`.

---

### 5.10. `ImportRulesFromFile` actualiza solo el perfil activo

**Descripción**  
`ImportRulesFromFile` (SettingsManager.cpp) llama `SyncCurrentRulesToActiveProfile`, que actualiza solo el perfil activo. Si el usuario está en un snapshot e importa, solo cambia el snapshot, no la maestra.

**Soluciones propuestas**
1. Documentar el comportamiento actual.
2. Preguntar al usuario si desea importar al perfil activo o a la maestra.
3. Importar siempre a la maestra y luego seleccionar la maestra.

**Recomendación**  
Opción 2. Es la más clara para el usuario. La opción 3 puede sorprender. La opción 1 es aceptable si el comportamiento es intencional.

**Tareas**
- En `ImportRulesFromFile`, mostrar un diálogo con dos opciones: "Importar al perfil activo" o "Importar a la configuración maestra".
- Según la elección, llamar `SyncCurrentRulesToActiveProfile` o asignar a `g_MasterRules` y `SavePluginSettings`.

**Ficheros a modificar**: `ConfigDialogs.cpp` (`ImportRulesWithDialog`, que es donde se muestra el diálogo al usuario), `main.cpp` (flujo `-import` por CLI, si se decide aplicar la misma política), `SettingsManager.cpp` (si se opta por añadir parámetro a `ImportRulesFromFile`).

---

### 5.11. `CoInitialize` sin comprobación de retorno

**Descripción**  
`_tWinMain` (main.cpp) invoca `CoInitialize(NULL)` sin comprobar el retorno. Si devuelve `RPC_E_CHANGED_MODE` (alguien ya inicializó el hilo como MTA), el `CoUninitialize` posterior desbalancea.

**Soluciones propuestas**
1. Comprobar el retorno y solo llamar `CoUninitialize` si `SUCCEEDED(hr)`.
2. Usar `CoInitializeEx(NULL, COINIT_APARTMENTTHREADED)` y manejar `RPC_E_CHANGED_MODE`.

**Recomendación**  
Opción 2. Es más explícita y robusta frente a MTA heredado. Si devuelve `RPC_E_CHANGED_MODE`, continuar sin llamar `CoUninitialize` al final.

**Tareas**
- En `_tWinMain`, sustituir `CoInitialize(NULL)` por `HRESULT hrCo = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);` y guardar `bool needCoUninit = SUCCEEDED(hrCo);`.
- Al final, llamar `if (needCoUninit) CoUninitialize();`.

**Ficheros a modificar**: `main.cpp`.

---

### 5.12. `RegisterClass` sin comprobación de retorno

**Descripción**  
`RegisterClass` en `_tWinMain` (main.cpp) y en `CreateCallbackWindow` (dexpot.cpp, fuera de ámbito) no comprueba el retorno. Si falla por `ERROR_CLASS_ALREADY_EXISTS` es benigno, pero si falla por otra razón, `CreateWindow` devuelve `NULL`.

**Soluciones propuestas**
1. Comprobar el retorno y, si falla con `ERROR_CLASS_ALREADY_EXISTS`, continuar; si falla por otra razón, abortar.
2. Ignorar el retorno (comportamiento actual).

**Recomendación**  
Opción 1 en `main.cpp`. En `dexpot.cpp` (fuera de ámbito), mencionar para consideración futura.

**Tareas**
- En `_tWinMain`, comprobar `if (!RegisterClass(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) { /* error */ }`.
- Verificar `s_hMsgWnd` tras `CreateWindow` y abortar si es `NULL`.

**Ficheros a modificar**: `main.cpp`.

---

### 5.13. `WM_SHOW_CONFIG_EXT` como código muerto

**Descripción**  
`MsgWndProc` (main.cpp) maneja `WM_SHOW_CONFIG_EXT`, pero el broadcast usa `g_WM_ShowConfigGlobal`. El bucle principal intercepta `g_WM_ShowConfigGlobal` antes de `DispatchMessage`, así que `MsgWndProc` nunca lo ve. `WM_SHOW_CONFIG_EXT` es código muerto.

**Soluciones propuestas**
1. Eliminar el manejo de `WM_SHOW_CONFIG_EXT` y la definición.
2. Unificar en un solo mensaje.

**Recomendación**  
Opción 1. Es simple y elimina código muerto.

**Tareas**
- Eliminar el `else if (msg == WM_SHOW_CONFIG_EXT)` de `MsgWndProc`.
- Eliminar `#define WM_SHOW_CONFIG_EXT` de `resource.h` (o marcarlo como reservado).

**Ficheros a modificar**: `main.cpp`, `Resource.h`.

---

### 5.14. `Win11TabEventProc` con rango de eventos amplio

**Descripción**  
`Win11TabEventProc` (ExplorerEngine.cpp) usa `SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_OBJECT_NAMECHANGE, ...)`. El rango incluye decenas de eventos que el callback filtra. Considerar dos hooks separados (uno por evento) para reducir invocaciones.

**Soluciones propuestas**
1. Dos hooks separados, uno por evento.
2. Un solo hook pero filtrar en el callback (comportamiento actual).

**Recomendación**  
Opción 1. Reduce invocaciones del callback y el coste de filtrado.

**Tareas**
- En `MonitorThreadProc`, crear dos `HWINEVENTHOOK`: uno con `EVENT_SYSTEM_FOREGROUND` y otro con `EVENT_OBJECT_NAMECHANGE`.
- En `Win11TabEventProc`, eliminar el filtro por `event` (cada hook solo recibe su evento).
- En la limpieza, hacer `UnhookWinEvent` de ambos.

**Ficheros a modificar**: `ExplorerEngine.cpp`.

---

### 5.15. `GetWindowDesktop` enmascara errores

**Descripción**  
`WinNativeBackend::GetWindowDesktop` (DesktopBackend.h) devuelve `GetCurrentDesktop()` si `pGetWindowDesktopNumber` retorna < 0. Enmascara errores y puede rutear mal.

**Soluciones propuestas**
1. Devolver 0 (o -1) y que el llamador decida.
2. Mantener el fallback pero registrar advertencia.

**Recomendación**  
Opción 1. Es más correcta y permite al llamador distinguir entre "no se pudo determinar" y "escritorio actual". Requiere ajustar los llamadores.

**Tareas**
- En `GetWindowDesktop`, devolver `0` (o `-1`) si `d < 0`.
- En los llamadores (`ScanOpenExplorers`, `ProcessExplorers`), manejar el caso `0`/`-1` (p. ej. omitir la ventana del ruteo o registrarla con advertencia).
- Documentar el contrato en `DesktopBackend.h`.

**Ficheros a modificar**: `DesktopBackend.h`, `AppState.cpp` (`FindDesktopOfWindow`, que usa `GetWindowDesktop` en modo standalone), `ExplorerEngine.cpp` (`ProcessExplorers`, que verifica el resultado del movimiento standalone).

---

## Tabla resumen (orden global recomendado)

| # | Incidencia | Impacto | Solución recomendada | Esfuerzo | Ficheros a modificar |
|---|-----------|---------|---------------------|----------|---------------------|
| 3.1 | Regex recompilada por fila pintada | 🔴 Perf | Cache `s_LiveRx`, invalidar en `EN_CHANGE` | Bajo | ConfigDialogs.cpp |
| 3.2 | Regex en comparador de `std::sort` | 🔴 Perf | Precalcular `previewRank` antes de ordenar | Bajo | AppState.h, ConfigDialogs.cpp |
| 1.4 | Bucle `OnSetStringOption` → Dexpot | 🔴 Estabilidad | `SavePluginSettings(skipDexpotWrite=true)` + comparar con `SerializeRules` | Bajo | main.cpp, SettingsManager.h, SettingsManager.cpp |
| 1.5 | Descarga DLL sin verificación | 🔴 Seguridad | `nlohmann::json` + `MultiByteToWideChar(CP_UTF8)` + hash SHA-256 | Bajo | DesktopBackend.h (+ nueva dependencia `nlohmann/json.hpp`) |
| 1.6 | `;` en patrones rompe serialización | 🔴 Corrección | Escape/unescape de `;` en `SerializeRules`/`ParseRulesBlock` | Bajo | SettingsManager.h, SettingsManager.cpp |
| 2.1 | `GetCompiledRegex` no thread-safe | 🔴 Estabilidad | Compilación eager + eliminar lazy cache | Bajo | AppState.h, SettingsManager.cpp, ConfigDialogs.cpp, main.cpp, ExplorerEngine.cpp |
| 3.3 | `FindDesktopOfWindow` O(N×D) IPC | 🔴 Perf | Mapa `HWND→desktop` una pasada | Bajo | AppState.h, AppState.cpp, ExplorerEngine.h, ExplorerEngine.cpp |
| 3.4 | `IsExplorerProcess` con `OpenProcess` por ventana | 🔴 Perf | Set de PIDs con `CreateToolhelp32Snapshot` | Bajo | ExplorerEngine.cpp |
| 2.2 | Handle de evento reutilizado tras timeout | 🟠 Estabilidad | `std::promise`/`std::future` | Bajo | ExplorerEngine.h, ExplorerEngine.cpp |
| 2.3 | `StopEventMonitor` deja hilo vivo | 🟠 Estabilidad | `MsgWaitForMultipleObjects` + evento de parada | Medio | ExplorerEngine.h, ExplorerEngine.cpp |
| 2.4 | Subclase perdida tras reconexión | 🟠 Estabilidad | Reinstalar en `OnLoad` (o `OnConnected` si se toca dexpot) | Bajo | main.cpp |
| 2.5 | `s_GroupMoveCooldown` sin cota | 🟠 Memoria | Limpieza periódica en `ProcessExplorers` | Bajo | ExplorerEngine.cpp |
| 3.5 | `WriteDebugLog` I/O por línea | 🟠 Perf/Estab. | Handle persistente + mutex + rotación por contador | Bajo | AppState.h, AppState.cpp |
| 3.6 | `IsGroupyActive` caro y frecuente | 🟠 Perf | Cache TTL 2 s | Bajo | AppState.h, AppState.cpp |
| 3.7 | `GetDexpotDesktopName` IPC por fila | 🟠 Perf | Cache `g_DesktopNames` invalidado por eventos SDK | Bajo | AppState.h, AppState.cpp, main.cpp |
| 3.8 | `ProcessExplorers` síncrono en UI | 🟠 Perf/Estab. | Worker thread + `PostMessage` al UI | Medio | ExplorerEngine.h, ExplorerEngine.cpp, main.cpp, ConfigDialogs.cpp |
| 3.9 | `ScheduleEvaluation` debounce inanición | 🟠 Perf | Flag `pending` + timer de un solo disparo | Bajo | main.cpp |
| 3.10 | `GetTotalDesktops` en bucles calientes | 🟠 Perf | Cache actualizado por eventos SDK | Bajo | AppState.h, AppState.cpp, main.cpp |
| 3.11 | `ScanOpenExplorers` nuevo `IShellWindows` por llamada | 🟠 Perf | Cache en hilo UI | Bajo | ExplorerEngine.cpp |
| 3.12 | `SyncAllWindows` completo por evento | 🟠 Perf | Sync incremental por evento + sync completo solo en init | Medio | ExplorerEngine.cpp |
| 3.13 | `ResolveToUniversalPath` round-trip por ruta | 🟠 Perf | Skip si `\\` inicial | Bajo | ExplorerEngine.cpp |
| 4.1 | `s_ClosingWindows` sin expiración | 🟠 Estabilidad | `unordered_map<HWND, DWORD>` con expiración 5 s | Bajo | ExplorerEngine.cpp |
| 4.2 | `g_LastKnownPaths` reconstruido + bug de `return` | 🟠 Perf/Corrección | `unordered_map` + `continue` en dedup | Bajo | AppState.h, AppState.cpp, ExplorerEngine.cpp |
| 4.3 | `GetProp` por ventana sin chequeo Groupy | 🟢 Perf | Skip si `!IsGroupyActive()` cacheado | Bajo | ExplorerEngine.cpp |
| 4.4 | `GetSwitchingException` por ventana | 🟠 Perf | Mapa `HWND→sticky` precalculado | Bajo | ExplorerEngine.cpp |
| 4.5 | `IsHungAppWindow` sin timeout | 🟠 Perf | `SendMessageTimeout(WM_NULL, 100 ms)` | Bajo | ExplorerEngine.cpp |
| 4.6 | `OnWindowCreated` sin `ExploreWClass` | 🟢 Compat. | Añadir al filtro | Bajo | main.cpp |
| 5.1 | `ExplorerRouterHandler` en pila | 🟢 Estabilidad | `std::unique_ptr` | Bajo | main.cpp |
| 5.2 | `CreateCallbackWindow` sin check NULL | 🟢 Estabilidad | Comprobar en `Connect` | Bajo | main.cpp |
| 5.3 | Doble populate inicial del combo | 🟢 Perf | Mover populate a `WM_INITDIALOG` | Bajo | ConfigDialogs.cpp |
| 5.4 | `FindWindow` cada 2 s | 🟢 Perf | Cache TTL en watchdog | Bajo | main.cpp |
| 5.5 | Ejemplo regex mal escapado en `.rc` | 🟢 Doc | Corregir escape | Bajo | ExplorerRouter.rc |
| 5.6 | `ResolveToUniversalPath` un solo reintento | 🟢 Robustez | Bucle hasta 3 intentos | Bajo | ExplorerEngine.cpp |
| 5.7 | `NormalizeExplorerUrlToPath` buffer fijo | 🟢 Robustez | `std::vector<TCHAR>` dinámico | Bajo | ExplorerEngine.cpp |
| 5.8 | `WriteFullIniFile` ANSI | 🟢 Corrección | UTF-16LE con BOM | Medio | SettingsManager.cpp |
| 5.9 | `DeserializeRules` resetea perfil activo | 🟢 Corrección | Preservar perfil activo | Bajo | SettingsManager.cpp |
| 5.10 | `ImportRulesFromFile` solo perfil activo | 🟢 UX | Preguntar destino (activo o maestro) | Bajo | ConfigDialogs.cpp, main.cpp, SettingsManager.cpp |
| 5.11 | `CoInitialize` sin check | 🟢 Estabilidad | `CoInitializeEx` + flag `needCoUninit` | Bajo | main.cpp |
| 5.12 | `RegisterClass` sin check | 🟢 Estabilidad | Comprobar retorno | Bajo | main.cpp |
| 5.13 | `WM_SHOW_CONFIG_EXT` código muerto | 🟢 Limpieza | Eliminar | Bajo | main.cpp, Resource.h |
| 5.14 | `Win11TabEventProc` rango amplio | 🟢 Perf | Dos hooks separados | Bajo | ExplorerEngine.cpp |
| 5.15 | `GetWindowDesktop` enmascara errores | 🟢 Corrección | Devolver `0`/`-1` | Bajo | DesktopBackend.h, AppState.cpp, ExplorerEngine.cpp |
