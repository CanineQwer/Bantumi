/*
 * BANTUMI / KALAH - SERVER (Windows, Winsock2)
 * Build with MSVC:
 *   cl /EHsc /std:c++17 /O2 kalah_server_ascii.cpp ws2_32.lib /Fe:server.exe
 * Build with MinGW:
 *   g++ -std=c++17 -O2 -pthread -o server.exe kalah_server_ascii.cpp -lws2_32
 * Run:
 *   server.exe [port]
 */

#define WIN32_LEAN_AND_MEAN
#define _WINSOCK_DEPRECATED_NO_WARNINGS

#include <iostream>
#include <string>
#include <sstream>
#include <thread>
#include <memory>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#pragma comment(lib, "ws2_32.lib")

using socklen_t = int;

static const int PIT_COUNT = 6;
static const int START_STONES = 4;
static const int DEFAULT_PORT = 12345;

bool sendLine(SOCKET fd, const std::string& msg) {
  std::string out = msg + "\n";
  int sent = 0;
  while (sent < (int)out.size()) {
    int n = send(fd, out.c_str() + sent, (int)(out.size() - sent), 0);
    if (n <= 0) return false;
    sent += n;
  }
  return true;
}

bool recvLine(SOCKET fd, std::string& line) {
  line.clear();
  char ch;
  while (true) {
    int n = recv(fd, &ch, 1, 0);
    if (n <= 0) return false;
    if (ch == '\n') break;
    if (ch != '\r') line += ch;
  }
  return true;
}

struct MoveInfo {
  bool ok = false;
  bool extraTurn = false;
  int captured = 0;
  std::string error;
};

class KalahBoard {
public:
  int pits[2][PIT_COUNT];
  int store[2];

  KalahBoard() { reset(); }

  void reset() {
    for (int p = 0; p < 2; ++p) {
      store[p] = 0;
      for (int i = 0; i < PIT_COUNT; ++i)
        pits[p][i] = START_STONES;
    }
  }

  bool sideEmpty(int player) const {
    for (int i = 0; i < PIT_COUNT; ++i)
      if (pits[player][i] > 0) return false;
    return true;
  }

  bool gameOver() const {
    return sideEmpty(0) || sideEmpty(1);
  }

  void collectRest() {
    for (int p = 0; p < 2; ++p) {
      for (int i = 0; i < PIT_COUNT; ++i) {
        store[p] += pits[p][i];
        pits[p][i] = 0;
      }
    }
  }

  MoveInfo makeMove(int player, int pitIndex) {
    MoveInfo info;

    if (player < 0 || player > 1) {
      info.error = "Bad player";
      return info;
    }
    if (pitIndex < 0 || pitIndex >= PIT_COUNT) {
      info.error = "Pit must be from 1 to 6";
      return info;
    }
    if (pits[player][pitIndex] == 0) {
      info.error = "This pit is empty";
      return info;
    }

    int stones = pits[player][pitIndex];
    pits[player][pitIndex] = 0;

    int side = player;
    int pos = pitIndex;
    int lastSide = -1;
    int lastPit = -1;
    bool lastInStore = false;

    while (stones > 0) {
      if (side == player) {
        ++pos;
        if (pos == PIT_COUNT) {
          ++store[player];
          --stones;
          lastInStore = true;
          lastSide = -1;
          lastPit = -1;

          if (stones == 0) break;
          side = 1 - player;
          pos = -1;
        } else {
          ++pits[side][pos];
          --stones;
          lastInStore = false;
          lastSide = side;
          lastPit = pos;
        }
      } else {
        ++pos;
        if (pos == PIT_COUNT) {
          side = player;
          pos = -1;
          continue;
        }

        ++pits[side][pos];
        --stones;
        lastInStore = false;
        lastSide = side;
        lastPit = pos;
      }
    }

    if (!lastInStore && lastSide == player && lastPit >= 0 && pits[player][lastPit] == 1) {
      int oppositePit = PIT_COUNT - 1 - lastPit;
      int enemy = 1 - player;
      int enemyStones = pits[enemy][oppositePit];

      if (enemyStones > 0) {
        pits[player][lastPit] = 0;
        pits[enemy][oppositePit] = 0;
        store[player] += enemyStones + 1;
        info.captured = enemyStones + 1;
      }
    }

    info.ok = true;
    info.extraTurn = lastInStore;

    if (gameOver())
      collectRest();

    return info;
  }

  std::string stateLine(int currentPlayer) const {
    std::ostringstream out;
    out << "STATE " << (currentPlayer + 1) << " ";
    out << store[0] << " ";
    for (int i = 0; i < PIT_COUNT; ++i) out << pits[0][i] << " ";
    out << store[1] << " ";
    for (int i = 0; i < PIT_COUNT; ++i) out << pits[1][i] << " ";
    return out.str();
  }

  int winner() const {
    if (store[0] > store[1]) return 0;
    if (store[1] > store[0]) return 1;
    return -1;
  }
};

struct GameTable {
  SOCKET fds[2] = { INVALID_SOCKET, INVALID_SOCKET };
  KalahBoard board;
};

void sendState(GameTable& gt, int currentPlayer) {
  std::string s = gt.board.stateLine(currentPlayer);
  sendLine(gt.fds[0], s);
  sendLine(gt.fds[1], s);
}

void gameSessionFixed(std::shared_ptr<GameTable> gt) {
  std::cout << "[Server] Both players connected. Game started.\n";

  sendLine(gt->fds[0], "ROLE 1");
  sendLine(gt->fds[1], "ROLE 2");
  sendLine(gt->fds[0], "START");
  sendLine(gt->fds[1], "START");

  int current = 0;

  while (true) {
    sendState(*gt, current);
    sendLine(gt->fds[current], "YOUR_TURN");
    sendLine(gt->fds[1 - current], "WAIT");

    MoveInfo lastMove;
    int playedPit = 0;

    while (true) {
      std::string line;
      if (!recvLine(gt->fds[current], line)) {
        sendLine(gt->fds[1 - current], "OPPONENT_DISCONNECTED");
        closesocket(gt->fds[0]);
        closesocket(gt->fds[1]);
        std::cout << "[Server] Player disconnected.\n";
        return;
      }

      std::istringstream iss(line);
      std::string cmd;
      int pitNumber = 0;
      iss >> cmd >> pitNumber;

      if (cmd != "MOVE") {
        sendLine(gt->fds[current], "ERROR Bad command. Use: MOVE 1..6");
        continue;
      }

      lastMove = gt->board.makeMove(current, pitNumber - 1);
      if (!lastMove.ok) {
        sendLine(gt->fds[current], "ERROR " + lastMove.error);
        continue;
      }

      playedPit = pitNumber;
      sendLine(gt->fds[current], "MOVE_RESULT " + std::to_string(lastMove.extraTurn ? 1 : 0) +
        " " + std::to_string(lastMove.captured));
      sendLine(gt->fds[1 - current], "OPPONENT_MOVE " + std::to_string(playedPit) +
        " " + std::to_string(lastMove.captured));
      break;
    }

    if (gt->board.gameOver()) {
      sendState(*gt, current);
      int w = gt->board.winner();
      if (w == -1) {
        sendLine(gt->fds[0], "DRAW");
        sendLine(gt->fds[1], "DRAW");
      } else {
        sendLine(gt->fds[w], "WIN");
        sendLine(gt->fds[1 - w], "LOSE");
      }
      break;
    }

    if (!lastMove.extraTurn)
      current = 1 - current;
  }

  closesocket(gt->fds[0]);
  closesocket(gt->fds[1]);
  std::cout << "[Server] Game finished.\n";
}

int main(int argc, char* argv[]) {
  WSADATA wsaData;
  if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
    std::cerr << "WSAStartup failed\n";
    return 1;
  }

  int port = DEFAULT_PORT;
  if (argc > 1) port = std::stoi(argv[1]);

  SOCKET listenFd = socket(AF_INET, SOCK_STREAM, 0);
  if (listenFd == INVALID_SOCKET) {
    std::cerr << "socket() failed: " << WSAGetLastError() << std::endl;
    WSACleanup();
    return 1;
  }

  int opt = 1;
  setsockopt(listenFd, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = INADDR_ANY;
  addr.sin_port = htons(port);

  if (bind(listenFd, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
    std::cerr << "bind() failed: " << WSAGetLastError() << std::endl;
    closesocket(listenFd);
    WSACleanup();
    return 1;
  }

  if (listen(listenFd, 2) == SOCKET_ERROR) {
    std::cerr << "listen() failed: " << WSAGetLastError() << std::endl;
    closesocket(listenFd);
    WSACleanup();
    return 1;
  }

  std::cout << "+--------------------------------------+\n";
  std::cout << "|      BANTUMI / KALAH SERVER         |\n";
  std::cout << "+--------------------------------------+\n";
  std::cout << "[Server] Listening on port " << port << "...\n";

  while (true) {
    auto gt = std::make_shared<GameTable>();

    for (int i = 0; i < 2; ++i) {
      sockaddr_in cliAddr{};
      socklen_t cliLen = sizeof(cliAddr);
      SOCKET fd = accept(listenFd, (sockaddr*)&cliAddr, &cliLen);
      if (fd == INVALID_SOCKET) {
        std::cerr << "accept() failed: " << WSAGetLastError() << std::endl;
        --i;
        continue;
      }

      gt->fds[i] = fd;
      std::cout << "[Server] Player " << (i + 1)
        << " connected from " << inet_ntoa(cliAddr.sin_addr) << "\n";

      if (i == 0)
        sendLine(fd, "WAIT Waiting for second player...");
    }

    std::thread([gt]() { gameSessionFixed(gt); }).detach();
  }

  closesocket(listenFd);
  WSACleanup();
  return 0;
}
