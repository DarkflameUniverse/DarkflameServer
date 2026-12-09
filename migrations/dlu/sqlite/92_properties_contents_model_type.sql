/* The model type the behavior editor gave a property model (NULL: never given one). See the MySQL migration. */
ALTER TABLE properties_contents ADD COLUMN model_type INT DEFAULT NULL;
