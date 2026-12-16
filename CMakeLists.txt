cmake_minimum_required(VERSION 3.24)

# ELTA Data Studio (= EEDH) — единое название продукта во всей сборке.
project(ELTADataStudio
    VERSION 0.2.0
    DESCRIPTION "ELTA Data Studio — research ECG data harmonization and analysis workstation"
    LANGUAGES CXX)

# Рабочий проект с GUI живёт здесь. Старый каркас с ELTA_BUILD_GUI=OFF удалён:
# графический интерфейс является частью стандартной сборки.
add_subdirectory(elta_cardio_0.2/elta)
