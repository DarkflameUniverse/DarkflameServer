#include "UgcFileServer.h"
#include "UgcIconStore.h"

#include <gtest/gtest.h>

TEST(UgcFileServerTests, ParsesClientDownloadPath) {
	const auto request = UgcFileServer::ParseRequest("/3dservices/brickmodels/usermade/333/01152921504623590333.dds.sd0");
	ASSERT_TRUE(request.has_value());
	EXPECT_EQ(request->blueprintId, 1152921504623590333);
	EXPECT_EQ(request->extension, "dds");

	// Any folder, or none, comes before BrickModels
	EXPECT_TRUE(UgcFileServer::ParseRequest("/brickmodels/usermade/333/01152921504623590333.nif.sd0").has_value());
	EXPECT_TRUE(UgcFileServer::ParseRequest("/lwoclient/userbrickmodels/brickmodels/usermade/333/01152921504623590333.lxfml.sd0").has_value());
}

TEST(UgcFileServerTests, RejectsMalformedPaths) {
	// The bucket must be the id's last three digits
	EXPECT_FALSE(UgcFileServer::ParseRequest("/brickmodels/usermade/334/01152921504623590333.dds.sd0").has_value());
	// Not zero padded to 20 digits, or 3 for the bucket
	EXPECT_FALSE(UgcFileServer::ParseRequest("/brickmodels/usermade/333/1152921504623590333.dds.sd0").has_value());
	EXPECT_FALSE(UgcFileServer::ParseRequest("/brickmodels/usermade/33/00000000000000000033.dds.sd0").has_value());
	// Not an sd0, or not a UGC file type
	EXPECT_FALSE(UgcFileServer::ParseRequest("/brickmodels/usermade/333/01152921504623590333.dds").has_value());
	EXPECT_FALSE(UgcFileServer::ParseRequest("/brickmodels/usermade/333/01152921504623590333.exe.sd0").has_value());
	// Paths out of the folder
	EXPECT_FALSE(UgcFileServer::ParseRequest("/brickmodels/usermade/../01152921504623590333.dds.sd0").has_value());
	EXPECT_FALSE(UgcFileServer::ParseRequest("/brickmodels/usermade/333/../../../etc/passwd.dds.sd0").has_value());
	// Too big for an object id, or zero
	EXPECT_FALSE(UgcFileServer::ParseRequest("/brickmodels/usermade/999/99999999999999999999.dds.sd0").has_value());
	EXPECT_FALSE(UgcFileServer::ParseRequest("/brickmodels/usermade/000/00000000000000000000.dds.sd0").has_value());
	EXPECT_FALSE(UgcFileServer::ParseRequest("/somewhere/else.dds.sd0").has_value());
}

TEST(UgcFileServerTests, IconPath) {
	EXPECT_EQ(UgcIconStore::IconPath("ugc", true, 4123456789), std::filesystem::path("ugc") / "modular" / "789" / "4123456789" / "icon.dds.sd0");
	EXPECT_EQ(UgcIconStore::IconPath("ugc", false, 1152921504623590333), std::filesystem::path("ugc") / "models" / "333" / "1152921504623590333" / "icon.dds.sd0");
	EXPECT_EQ(UgcIconStore::IconPath("ugc", true, 4123456007), std::filesystem::path("ugc") / "modular" / "007" / "4123456007" / "icon.dds.sd0");
	EXPECT_EQ(UgcIconStore::IconPath("ugc", true, 4123456030), std::filesystem::path("ugc") / "modular" / "030" / "4123456030" / "icon.dds.sd0");
	EXPECT_EQ(UgcIconStore::IconPath("ugc", true, 4123456000), std::filesystem::path("ugc") / "modular" / "000" / "4123456000" / "icon.dds.sd0");
}
