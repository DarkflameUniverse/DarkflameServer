#ifndef __SERVICETYPE__H__
#define __SERVICETYPE__H__

enum class ServiceType : uint16_t {
	COMMON = 0,
	AUTH,
	CHAT,
	WORLD = 4,
	CLIENT,
	MASTER,
	UNKNOWN,
	// The UgcServer, which serves UGC icons over HTTP. Only between servers, never sent to the client
	UGC
};

#endif //!__SERVICETYPE__H__
