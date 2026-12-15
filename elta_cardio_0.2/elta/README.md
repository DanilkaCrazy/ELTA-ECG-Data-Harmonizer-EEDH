# ELTA Cardio 0.1 (начальный каркас)
Нужны MSVC 2022, CMake 3.24+, Qt 6.

    cmake -S . -B build -DCMAKE_PREFIX_PATH=C:/Qt/<версия>/msvc2022_64
    cmake --build build --config Release
    C:/Qt/<версия>/msvc2022_64/bin/windeployqt build/Release/elta.exe

Дальше по ТЗ: проекты и project.json, PostgreSQL с миграциями, HDF5, адаптеры WFDB/MAT/CSV, тесты.
