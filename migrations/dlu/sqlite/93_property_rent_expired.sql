/* The due date a property's lease expired at once that expiry was handled (0: running). See the MySQL migration. */
ALTER TABLE properties ADD COLUMN rent_expired_at BIGINT NOT NULL DEFAULT 0;
