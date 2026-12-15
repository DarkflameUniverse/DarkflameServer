/* properties.rent_expired_at is the due date a property's lease expired at once that expiry was handled (the expired
   mail sent): 0 while the lease runs, cleared by the next payment. */
SET @dlu_column = (SELECT IF(COUNT(*) = 0, 'ALTER TABLE properties ADD COLUMN rent_expired_at BIGINT NOT NULL DEFAULT 0', 'DO 0') FROM information_schema.columns
	WHERE table_schema = DATABASE() AND table_name = 'properties' AND column_name = 'rent_expired_at');
PREPARE dlu_column_stmt FROM @dlu_column;
EXECUTE dlu_column_stmt;
DEALLOCATE PREPARE dlu_column_stmt;
