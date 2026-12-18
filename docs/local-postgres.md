# Локальная PostgreSQL 15 для разработки

Целевая версия — **PostgreSQL 15.x x64** (совпадает с CI). Пароли и строки подключения не хранятся в Git: используются переменные окружения `PGHOST`, `PGPORT`, `PGUSER`, `PGDATABASE`, `PGPASSWORD`.

## Вариант A — winget (от имени администратора)

```
winget install --id PostgreSQL.PostgreSQL.15 --exact --source winget
psql --version
pg_isready -h localhost -p 5432
```

## Вариант B — переносимые бинарники (без прав администратора)

Скачать `postgresql-15.20-1-windows-x64-binaries.zip` с `get.enterprisedb.com`, распаковать, затем:

```
<bin>\initdb.exe -D <data> -U postgres --auth=scram-sha-256 --pwfile=<password-file> --encoding=UTF8
<bin>\pg_ctl.exe -D <data> -o "-c listen_addresses=localhost -p 5432" -l <log> start
REM Пароль передаётся только через PGPASSWORD в переменных окружения, не в Git.
```

Если сервер должен пережить завершение оболочки, запускайте `postgres.exe` отдельным процессом (`Start-Process`).

## Подготовка тестовой БД

```
createdb -h localhost -U postgres elta_test
psql -v ON_ERROR_STOP=1 -h localhost -U postgres -d elta_test -f elta_cardio_0.2/elta/migrations/001_omop_cdm55.sql
psql -v ON_ERROR_STOP=1 -h localhost -U postgres -d elta_test -f elta_cardio_0.2/elta/migrations/002_elta_extension.sql
```

## Запуск интеграционных тестов

```
$env:PGHOST='localhost'; $env:PGPORT='5432'; $env:PGUSER='postgres'
$env:PGDATABASE='elta_test'; $env:ELTA_TEST_PGDATABASE='elta_test'
# Пароль задаётся через переменную окружения, не в файле репозитория:
# $env:PGPASSWORD='<ваш пароль postgres>'
build/msvc-x64/elta_cardio_0.2/elta/Release/elta_tests.exe
```

Без `ELTA_TEST_PGDATABASE` PostgreSQL-тест пропускается (`QSKIP`).
