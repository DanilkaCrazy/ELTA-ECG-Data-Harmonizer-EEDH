-- Профиль совместимости OMOP CDM 5.4 на официальных DDL OHDSI.
-- Комментарии к колонкам elta.* перенесены в 002_elta_extension.sql,
-- чтобы не зависеть от порядка выполнения миграций.
\ir generated/5.4/OMOPCDM_postgresql_5.4_ddl.sql
\ir generated/5.4/OMOPCDM_postgresql_5.4_primary_keys.sql
\ir generated/5.4/elta_vocabulary_unique.sql
\ir generated/5.4/OMOPCDM_postgresql_5.4_indices.sql
\ir generated/5.4/OMOPCDM_postgresql_5.4_constraints.sql
