/* bbb_autosave.held_at: see the MySQL migration. */
ALTER TABLE bbb_autosave ADD COLUMN held_at BIGINT NOT NULL DEFAULT 0;
