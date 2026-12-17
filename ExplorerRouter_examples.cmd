:: Aplicar reglas ahora (ideal para tarea programada 10s tras iniciar sesión)
ExplorerRouter.exe -apply

:: Añadir regla para carpeta literal en el escritorio 2 con "Detener aquí"
ExplorerRouter.exe -add 2 "C:\Trabajo\Proyectos" 1

:: Añadir regla en el escritorio activo actual
ExplorerRouter.exe -add "D:\Descargas" 1

:: Crear snapshot temporal, exportar e importar reglas
ExplorerRouter.exe -snapshot
ExplorerRouter.exe -export "C:\Backup\mis_reglas.txt"
ExplorerRouter.exe -import "C:\Backup\mis_reglas.txt"

:: Activar/desactivar flags de navegación y duplicados
ExplorerRouter.exe -onnavigate 1 -nodupes 1
