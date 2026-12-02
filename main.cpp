#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include"Novice.h"
#include <imgui.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include<cstring>
#include <cstdint>
#include<cstdio>
#include<vector>

#pragma comment(lib, "Ws2_32.lib")

enum class MessageType : uint16_t {
	Text = 1, AssignPlayerId = 2, JoinRequest = 3,
	WorldState = 4, Disconnect = 5,PlayerInput = 6,
};
struct PlayerState {

	uint16_t id, x, y;
};
std::vector<PlayerState> players;
uint16_t playerId = 0;
char keys[256]{};
std::vector<char> SendBuffer;
std::vector<char> receiveBuffer;

// Windowsアプリのmain関数。ImGuiを使うため、Debugで実行する。
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
	Novice::Initialize("NT1_01_00", 1280, 720);
	char host[64] = "34.104.202.113";
	char port[8] = "8000"; // 01_00・01_01のEcho用ポート
	bool connected = false;

	//最後に受信した情報
	uint16_t receivedType = 0;
	uint16_t receivedPayloadSize = 0;
	//uint16_t receivedBytes = 0;
	int receivedFrameCount = 0;

	int connectionError = 0;
	int loopCount = 0;

	// TODO 1: 通信用の変数を用意し、Winsockを初期化する。
	//通信を使い始めるとき
	WSADATA wsaData{};
	WSAStartup(MAKEWORD(2, 2), &wsaData);

	SOCKET clientSocket = INVALID_SOCKET;

	while (Novice::ProcessMessage() == 0) {
		Novice::BeginFrame();
#ifdef USE_IMGUI
		ImGui::SetNextWindowPos(ImVec2(20, 20), ImGuiCond_Once);
		ImGui::SetNextWindowSize(ImVec2(600, 200), ImGuiCond_Once);
		ImGui::Begin("TCP Connection");
		ImGui::BeginDisabled(connected);
		ImGui::InputText("Host", host, sizeof(host));
		ImGui::InputText("Port", port, sizeof(port));
		ImGui::EndDisabled();


		//ソケットとは、プログラムがネットワークを通じてデータを送受信するための窓口です。
		// ソケットを作成する

		if (!connected && ImGui::Button("Connect")) {

			connectionError = 0;

			addrinfo hints{};
			hints.ai_family = AF_INET;
			hints.ai_socktype = SOCK_STREAM;
			hints.ai_protocol = IPPROTO_TCP;

			addrinfo* address = nullptr;

			//getaddrinfoは、	接続先のIPアドレスやポート番号を取得する
			int result = getaddrinfo(host, port, &hints, &address);

			if (result != 0) {

				connectionError = result;

			} else {

				//socketは、TCP通信を行うためのソケットを作成
				clientSocket = socket(address->ai_family, address->ai_socktype, address->ai_protocol);

				if (clientSocket == INVALID_SOCKET) {

					connectionError = WSAGetLastError();

				} else {

					//connectは、サーバーに接続要求を送るもの
					if (connect(clientSocket, address->ai_addr, static_cast<int>(address->ai_addrlen)) == SOCKET_ERROR) {

						connectionError = WSAGetLastError();

						closesocket(clientSocket);
						clientSocket = INVALID_SOCKET;

					} else {

						connected = true;
						u_long mode = 1;
						connected = ioctlsocket(clientSocket, FIONBIO, &mode) == 0;
					}
				}

				freeaddrinfo(address);
			}

			if (connected) {

				uint16_t payloadSize = 0;
				uint16_t typeValue = 
					static_cast<uint16_t>(MessageType::JoinRequest);

				char sendBuffer[4]{};

				std::memcpy(sendBuffer, &payloadSize, 2);
				std::memcpy(sendBuffer + 2, &typeValue, 2);
				SendBuffer.insert(SendBuffer.end(), sendBuffer, sendBuffer + 4);

				// send()は、サーバーにデータを送信する
				int sentBytes = send(clientSocket, sendBuffer, sizeof(sendBuffer), 0);

				if (sentBytes != sizeof(sendBuffer)) {

					connectionError = WSAGetLastError();

					closesocket(clientSocket);
					clientSocket = INVALID_SOCKET;
					connected = false;
				}
			}
	    }


        if (connected) {

			// ① データを受信する recv()
			char chunk[2048]{};

			int n = recv(clientSocket, chunk, sizeof(chunk), 0);

			// ② 受信したデータをReceiveBufferに追加する
			if (n > 0) {

				if (receiveBuffer.size() + n > 4096) {
					connected = false;
				} else {
					//
					receiveBuffer.insert(receiveBuffer.end(), chunk, chunk + n);
				}

			} else if (n == 0) {

				// サーバーが接続を終了した
				connected = false;

			} else {

				int error = WSAGetLastError();

				if (error != WSAEWOULDBLOCK) {
					connected = false;
				}
			}

			// ③ 受信データを解析する
			while (connected && receiveBuffer.size() >= 4) {

				uint16_t payloadSize = 0;
				uint16_t type = 0;

				// ヘッダーを読み取る
				std::memcpy(&payloadSize, receiveBuffer.data(), 2);
				std::memcpy(&type, receiveBuffer.data() + 2, 2);

				// 本文サイズを確認
				if (payloadSize > 1024) {
					connected = false;
					break;
				}

				int frameSize = 4 + payloadSize;

				// メッセージ全体が揃っていない場合
				if (receiveBuffer.size() < frameSize) {
					break;
				}

				receivedType = type;
				receivedPayloadSize = payloadSize;

				// 本文の先頭
				const char* payload = receiveBuffer.data() + 4;

				receivedFrameCount++;

				// AssignPlayerId
				if (receivedType == static_cast<uint16_t>(MessageType::AssignPlayerId) && payloadSize == 2) {

					std::memcpy(&playerId, payload, 2);
				}

				// WorldState
				else if (receivedType == static_cast<uint16_t>(MessageType::WorldState) && payloadSize >= 2) {

					uint16_t count = 0;

					std::memcpy(&count, payload, 2);

					if (count <= 128 && payloadSize == 2 + count * 6) {

						players.resize(count);

						for (int i = 0; i < count; i++) {

							std::memcpy(&players[i].id, payload + 2 + i * 6, 2);

							std::memcpy(&players[i].x, payload + 4 + i * 6, 2);

							std::memcpy(&players[i].y, payload + 6 + i * 6, 2);
						}
					}
				}

				// ④ 処理済みのメッセージを削除する
				receiveBuffer.erase(receiveBuffer.begin(), receiveBuffer.begin() + frameSize);
			}

			// 通信エラーなどで切断された場合
			if (!connected) {

				closesocket(clientSocket);
				clientSocket = INVALID_SOCKET;

				players.clear();
				receiveBuffer.clear();
				playerId = 0;
			}
		}

		ImGui::SameLine();
		ImGui::BeginDisabled(!connected);
		//Disconnectは、サーバーとのTCP通信を終了する意味です
		if (ImGui::Button("Disconnect")) {
			// TODO 3: ソケットを閉じ、未接続の状態へ戻す。
			// C++の抜枠： Disconnectボタンの中
			//TCP接続を終了する
			(clientSocket);//colsesocketを実行し、ソケットを無効化させる
			//ソケットを無効化する
			clientSocket = INVALID_SOCKET;
			//接続状態を未接続にする
			connected = false;
			//送信バッファを初期化する
			SendBuffer.clear();
			//受信バッファを初期化する
			receiveBuffer.clear();
			//プレイヤー情報を初期化する
			players.clear();
			//プレイヤーIDを初期化する
			playerId = 0;

		}

		 // プレイヤーを描画する
		for (const PlayerState& player : players) {

			uint32_t color = player.id == playerId ? 0xFFAB40FF : 0x55BD79FF;
			Novice::DrawEllipse(player.x, player.y, 16, 16, 0.0f, color, kFillModeSolid);
		
			if (player.id == playerId) {
				loopCount++;
				int ring = 20 + static_cast<int>(loopCount % 30); // 20~49pxを繰り返す
				Novice::DrawEllipse(player.x, player.y, ring, ring, 0.0f, 0xFFAB40FF, kFillModeWireFrame);
			}
		}

		Novice::GetHitKeyStateAll(keys);
		//以下は接続中に行う
		uint16_t inputBits = 0;
		if(keys[DIK_W]){inputBits |= 0x0001;}
		if(keys[DIK_S]){inputBits |= 0x0002;}
		if(keys[DIK_A]){inputBits |= 0x0004;}
		if(keys[DIK_D]){inputBits |= 0x0008;}

		uint16_t InputPayloadSize = 2;
		MessageType type = MessageType::PlayerInput;
		char sendFrame[6]{};
		std::memcpy(sendFrame, &InputPayloadSize, 2);
		std::memcpy(sendFrame + 2, &type, 2);
		std::memcpy(sendFrame + 4, &inputBits, 2);

		int frameSize = 6;
		int sentBytes = 0;
		while (connected && sentBytes < frameSize)
		{
			int N = send(clientSocket, sendFrame + sentBytes,
				frameSize - sentBytes, 0);
			if (N <= 0) {
				connected = false;
			}
			sentBytes += N;
			if (!SendBuffer.empty()) {
				int N2 = send(clientSocket, SendBuffer.data(), static_cast<int>(SendBuffer.size()),0);
				if (N2 > 0) {
					SendBuffer.erase(SendBuffer.begin(), SendBuffer.begin() + N2);
				} else if (N2 == 0 || WSAGetLastError() != WSAEWOULDBLOCK) {
					connected = false;
				}
			}

		}

		ImGui::EndDisabled();//無効にする範囲を終了する。
		ImGui::Text("Status: %s", connected ? "Connected" : "Not connected");
		ImGui::Text("Received Type: %d", receivedType);
		ImGui::Text("Payload Size: %d", receivedPayloadSize);
		ImGui::Text("Received Frames: %d", receivedFrameCount);
		ImGui::Text("Players: %d", (int)players.size());
		ImGui::Text("Game loop: %d", loopCount);
		ImGui::Text("Connection Error: %d", connectionError);
		ImGui::End();
#endif

		Novice::EndFrame();
	}

	// TODO 4: 接続が残っていれば閉じ、Winsockを終了する。
	//アプリ終了後(ループ後)
	if (clientSocket != INVALID_SOCKET) {
		closesocket(clientSocket);
	}
	WSACleanup();//Winsockの使用を終了するための処理です。ソケット1個だけを閉じる関数ではありません。

	Novice::Finalize();
	return 0;
}
