#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <curl/curl.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <queue>
#include <sstream>
#include <string>
#include <thread>
#include <typeinfo>
#include <unordered_map>
#include <variant>
#include <vector>

#include "net/https/httpCodec.hpp"
#include "net/protocol/messenger.hpp"
#include "net/routing/router.hpp"
#include "net/transport/session.hpp"
#include "net/transport/socket_compat.hpp"
#include "net/websocket/webSocket.hpp"

#ifdef _WIN32
#	include <winsock2.h>
#	include <ws2tcpip.h>
#	pragma comment(lib, "Ws2_32.lib")

#else
#	include <arpa/inet.h>
#	include <cerrno>
#	include <netdb.h>
#	include <netinet/in.h>
#	include <sys/socket.h>
#	include <unistd.h>

#endif

namespace anime::net {
	using anime::app::Context;
	using anime::protocol::AppRequest;
	using anime::protocol::AppResponse;

	inline constexpr uint16_t DEFAULT_BUFLEN = 512;

	inline constexpr uint16_t SERVER_PORT = 443;

	inline constexpr uint16_t INTERNAL_HTTP_PORT = 8081;
	inline constexpr uint16_t INTERNAL_WS_PORT = 8080;

	struct Request {
		SocketHandle client;
		AppRequest request;
	};

	struct Response {
		SocketHandle client;
		AppResponse response;
	};

	struct WebSOCKFrame {
		bool fin;
		uint8_t opcode;
		std::vector<uint8_t> payload;
	};

	class NetService {
	public:
		explicit NetService(Context& context);

		void start();

		void run();

		void stop();

	private:
		Context& context;
		std::atomic_bool running = false;
		std::vector<std::thread> listenerThreads;

		void tcpServer(uint16_t socket, void (NetService::*handler)(SocketHandle));

		void websocketHandler(SocketHandle ClientSocket);

		void httpHandler(SocketHandle ClientSocket);
	};

} // namespace anime::net
