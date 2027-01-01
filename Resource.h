#pragma once

#ifndef IDC_STATIC
#define IDC_STATIC (-1)
#endif

// IDs de opciones persistentes en Dexpot SDK
#define OPT_RULES_STRING        1
#define OPT_AUTO_APPLY          2
#define OPT_DEDUPLICATE         3
#define OPT_GROUPY_AWARE        4
#define OPT_LANGUAGE            5
#define OPT_APPLY_STARTUP       6
#define OPT_SIGNATURES_STRING   7
#define OPT_VISUAL_FX           8
#define OPT_LOG_ENABLED         9

// Hotkeys registrables en Dexpot SDK
#define HOTKEY_APPLY_RULES      10
#define HOTKEY_SHOW_CONFIG      11

// Iconos propios incrustados (IDI_APP_ICON = 100 para ser el icono principal del .exe)
#define IDI_APP_ICON            100
#define IDI_ARROW_UP            101
#define IDI_ARROW_DOWN          102
#define IDI_STAY_DESK           103

// Iconos de escritorios 1..20 (IDs consecutivos 201..220)
#define IDI_DESK_BASE           200
#define IDI_DESK_1              201
#define IDI_DESK_2              202
#define IDI_DESK_3              203
#define IDI_DESK_4              204
#define IDI_DESK_5              205
#define IDI_DESK_6              206
#define IDI_DESK_7              207
#define IDI_DESK_8              208
#define IDI_DESK_9              209
#define IDI_DESK_10             210
#define IDI_DESK_11             211
#define IDI_DESK_12             212
#define IDI_DESK_13             213
#define IDI_DESK_14             214
#define IDI_DESK_15             215
#define IDI_DESK_16             216
#define IDI_DESK_17             217
#define IDI_DESK_18             218
#define IDI_DESK_19             219
#define IDI_DESK_20             220

// Diálogos
#define IDD_CONFIG_DIALOG       301
#define IDD_CAPTURE_DIALOG      302
#define IDD_ABOUT_DIALOG        303

// Controles Diálogo Principal
#define IDC_COMBO_DESKTOP       1001
#define IDC_EDIT_PATTERN        1002
#define IDC_CHK_STOP            1003
#define IDC_BTN_ADD             1004
#define IDC_BTN_CANCEL_EDIT     1005
#define IDC_LIST_RULES          1006
#define IDC_BTN_UP              1007
#define IDC_BTN_DOWN            1008
#define IDC_BTN_DELETE          1009
#define IDC_BTN_CAPTURE         1010
#define IDC_CHK_AUTO            1011
#define IDC_CHK_DEDUP           1012
#define IDC_CHK_GROUPY          1013
#define IDC_LBL_GROUPY_STATUS   1014
#define IDC_BTN_APPLY           1015
#define IDC_BTN_ABOUT           1016
#define IDC_LBL_DESKTOP         1017

#define IDC_CHK_APPLY_STARTUP   1018
#define IDC_COMBO_PROFILE       1019
#define IDC_BTN_SNAPSHOT        1020
#define IDC_CHK_ENABLE_LOG      1021
#define IDC_CHK_VISUAL_FX       1022 

// Controles Diálogo Captura
#define IDC_LIST_OPEN_WINDOWS   2001
#define IDC_COMBO_CAP_DESKTOP   2002
#define IDC_BTN_ADD_CAPTURED    2003
#define IDC_BTN_REFRESH_CAP     2004
#define IDC_BTN_BRING_GROUP     2005

// Controles Diálogo About / Ayuda
#define IDC_COMBO_LANG          3001
#define IDC_LBL_ABOUT_DESC      3002
#define IDC_EDIT_ABOUT_HELP     3003

// Mensajes e IPC
#define WM_TRAYICON             (WM_USER + 101)
#define CLI_COPYDATA_MAGIC      0x4552434C

// Unico temporizador: agrupa rafagas de eventos del Explorer
#define TIMER_DEBOUNCE            7001

// hotkeys globales (solo modo standalone, no Dexpot)
#define HOTKEY_GLOBAL_APPLY       7001
#define HOTKEY_GLOBAL_SHOW_CONFIG 7002

// Comandos de menú bandeja y menús contextuales
#define IDM_TRAY_CONFIG         6001
#define IDM_TRAY_APPLY          6002
#define IDM_TRAY_EXIT           6003

#define IDM_CTX_EDIT            6101
#define IDM_CTX_DELETE          6102
#define IDM_CTX_COPY            6103
#define IDM_CTX_EXPORT          6104
#define IDM_CTX_IMPORT          6105
#define IDM_CTX_CLOSE_WND       6106

// Desplazamiento para cadenas en inglés (ID Español + 1000)
#define LANG_OFFSET_EN          1000

// Cadenas de recursos (Español: 4001..4068 | Inglés: 5001..5068)
#define IDS_APP_TITLE           4001
#define IDS_BTN_ADD             4002
#define IDS_BTN_UPDATE          4003
#define IDS_COL_DESKTOP         4004
#define IDS_COL_PATTERN         4005
#define IDS_COL_ONMATCH         4006
#define IDS_MATCH_STOP          4007
#define IDS_MATCH_CONTINUE      4008
#define IDS_DESKTOP_FALLBACK    4009
#define IDS_ERR_REGEX           4010
#define IDS_ERR_SYNTAX_TITLE    4011
#define IDS_ERR_NO_DEXPOT       4012
#define IDS_GROUPY_ACTIVE       4013
#define IDS_GROUPY_INACTIVE     4014
#define IDS_CAP_COL_DESKTOP     4015
#define IDS_CAP_COL_PATH        4016
#define IDS_CAP_COL_GROUPY      4017
#define IDS_CAP_ADDED           4018
#define IDS_TIP_STOP            4019
#define IDS_TIP_AUTO            4020
#define IDS_TIP_DEDUP           4021
#define IDS_TIP_GROUPY          4022
#define IDS_STAY_CURRENT_DESK   4023
#define IDS_ABOUT_TITLE         4024
#define IDS_ABOUT_DESC          4025
#define IDS_LBL_DESKTOP         4026
#define IDS_CHK_STOP            4027
#define IDS_BTN_CANCEL          4028
#define IDS_BTN_DELETE          4029
#define IDS_BTN_CAPTURE         4030
#define IDS_CHK_AUTO            4031
#define IDS_CHK_DEDUP           4032
#define IDS_CHK_GROUPY          4033
#define IDS_BTN_APPLY           4034
#define IDS_BTN_CLOSE           4035
#define IDS_CAP_TITLE           4036
#define IDS_CAP_BTN_BRING_GROUP 4037
#define IDS_CAP_BTN_CREATE      4038
#define IDS_CAP_BTN_REFRESH     4039
#define IDS_CAP_COL_TARGET      4040
#define IDS_CAP_TARGET_NONE     4041
#define IDS_TRAY_CONFIG         4042
#define IDS_TRAY_APPLY          4043
#define IDS_TRAY_EXIT           4044

#define IDS_ERR_DLL_DOWNLOAD    4045

#define IDS_TIP_BRING_GROUP     4046
#define IDS_CHK_APPLY_STARTUP   4047
#define IDS_TIP_APPLY_STARTUP   4048
#define IDS_PROFILE_MASTER      4049
#define IDS_BTN_SNAPSHOT        4050
#define IDS_TIP_SNAPSHOT        4051
#define IDS_SNAPSHOT_CREATED    4052

#define IDS_CONFIRM_DEL_SNAP    4053
#define IDS_CONFIRM_DEL_TITLE   4054

#define IDS_CTX_EDIT            4055
#define IDS_CTX_DELETE          4056
#define IDS_CTX_COPY            4057
#define IDS_CTX_EXPORT          4058
#define IDS_CTX_IMPORT          4059
#define IDS_CTX_CLOSE_WND       4060
#define IDS_HK_APPLY_RULES      4061
#define IDS_HK_SHOW_CONFIG      4062
#define IDS_ABOUT_HELP_TEXT     4063
#define IDS_EXPORT_OK           4064
#define IDS_IMPORT_OK           4065
#define IDS_FILE_ERR            4066
#define IDS_CHK_ENABLE_LOG      4067
#define IDS_BTN_MERGE           4068
#define IDS_MSG_RULES_NEED_REVIEW  4069
#define IDS_MSG_CLOSE_CURR_WIN  4070
#define IDS_CHK_VISUAL_FX       4071
#define IDS_CHK_VISUAL_FX_UNAVAIL  4072

// Fase 3.0: aviso sobre el ajuste "Mostrar ruta completa" del Explorador
#define IDS_MSG_EXPLORER_FULLPATH_TITLE  4073
#define IDS_MSG_EXPLORER_FULLPATH_BODY   4074
