/* held_at: when the server couldn't rebuild this autosave into models (Unix seconds), 0 otherwise. A held autosave is
   kept as it is and not rebuilt again; the client's next autosave replaces it. */
ALTER TABLE bbb_autosave ADD COLUMN held_at BIGINT NOT NULL DEFAULT 0;
