/* properties_contents.model_type is the model type the behavior editor gave the model (modelTypeChanged), sent in the
   model's config as modelType. NULL: never given one, and every model saved before this column (premade models load
   as -1 and brick built ones as standard, 2). */
SET @dlu_column = (SELECT IF(COUNT(*) = 0, 'ALTER TABLE properties_contents ADD COLUMN model_type INT NULL DEFAULT NULL', 'DO 0') FROM information_schema.columns
	WHERE table_schema = DATABASE() AND table_name = 'properties_contents' AND column_name = 'model_type');
PREPARE dlu_column_stmt FROM @dlu_column;
EXECUTE dlu_column_stmt;
DEALLOCATE PREPARE dlu_column_stmt;
