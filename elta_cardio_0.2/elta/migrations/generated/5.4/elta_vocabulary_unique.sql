DO $$
BEGIN
    IF NOT EXISTS (
        SELECT 1 FROM pg_constraint
        WHERE conname = 'unq_vocabulary'
          AND conrelid = 'public.vocabulary'::regclass
    ) THEN
        ALTER TABLE public.vocabulary ADD CONSTRAINT unq_vocabulary UNIQUE (vocabulary_id);
    END IF;
END $$;
