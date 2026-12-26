# foo_vis_led6: spettro LED a 6 canali (foobar2000 x64)

## Build
Richiede VS 2022 aggiornato (C++ desktop, ATL non necessario), CMake >= 3.24 e l'SDK di foobar2000.
La cartella SDK deve contenere pfc/, foobar2000/ e columns_ui-sdk/ (https://github.com/reupen/columns_ui-sdk).

    cmake -S . -B build -A x64 -DFB2K_SDK_ROOT=C:/dev/fb2k-sdk
    cmake --build build --config Release

Senza Columns UI: -DLED6_COLUMNS_UI=OFF. Solo test: -DLED6_TESTS_ONLY=ON.
Installazione: comprimere foo_vis_led6.dll in un .zip, rinominarlo .fb2k-component
e aprirlo con foobar2000 (struttura x64: la DLL va nella cartella x64/ dello zip).

## Stato di verifica
- Core (DSP, mappa canali, preset, serializzazione, coda): compilato e testato con g++ su Linux.
- Renderer: solo controllo sintattico con MinGW.
- Agganci SDK (src/fb2k) e CMake: scritti sugli header reali, MAI compilati con MSVC.

## Agganci SDK
- visualisation_manager::create_stream, get_absolute_time, get_chunk_absolute: view.cpp
- ui_element / ui_element_instance: dui_element.cpp
- uie::container_uie_window_v3, uie::window_factory: cui_panel.cpp
- cfg_var_modern::cfg_blob: store.cpp (solo SDK 2.0+)
- DECLARE_COMPONENT_VERSION: component.cpp

## Dipendenze dalla versione dell'SDK
audio_sample è double su x64 (SDK 2.0); visualisation_stream e cfg_blob vanno ricontrollati se si cambia SDK.
