/* The MD5 (32 lowercase hex digits) and size of each UGC file as the client has it once inflated. kind 0 is a player model (storage_id is its ugc id) and kind 1 a combination of car or rocket modules (storage_id is the combination id). Worlds read these to answer REQUEST_UGC_MANIFEST_INFO */
CREATE TABLE IF NOT EXISTS ugc_file_checksums (
	kind INT NOT NULL,
	storage_id BIGINT NOT NULL,
	file VARCHAR(32) NOT NULL,
	md5 CHAR(32) NOT NULL,
	size INT UNSIGNED NOT NULL,
	PRIMARY KEY (kind, storage_id, file)
);

/* The combination of modules a car or rocket build shares its files with, 0 until it is known */
ALTER TABLE ugc_modular_build ADD COLUMN combination_id BIGINT NOT NULL DEFAULT 0;
