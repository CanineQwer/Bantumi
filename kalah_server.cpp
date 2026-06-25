/*
 * КАЛАХ / BANTUMI — СЕРВЕР (Windows, Winsock2)
 * Правила как в Nokia 3310 Bantumi: 6 лунок, по 4 камня, свой калах справа.
 *
 * Компиляция (MinGW): g++ -std=c++17 -O2 -pthread -o server.exe kalah_server.cpp -lws2_32
 * Компиляция (MSVC):  cl /EHsc /O2 kalah_server.cpp ws2_32.lib
 * Запуск: server.exe [port]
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

static const int PITS = 6;
static const int START_STONES = 4;
static const int DEFAULT_PORT = 12345;

struct MoveInfo {
  bool again = false;
  bool capture = false;
  int captured = 0;
};

class KalahBoard {
public:
  int pits[2][PITS];
  int store[2];

  KalahBoard() { reset(); }

  void reset() {
    for (int p = 0; p < 2; ++p) {
      for (int i = 0; i < PITS; ++i)
        pits[p][i] = START_STONES;
      store[p] = 0;
    }
  }

  bool sideEmpty(int player) const {
    for (int i = 0; i < PITS; ++i)
      if (pits[player][i] > 0) return false;
    return true;
  }

  void collectRest() {
    for (int p = 0; p < 2; ++p) {
      for (int i = 0; i < PITS; ++i) {
        store[p] += pits[p][i];
        pits[p][i] = 0;
      }
    }
  }

  // Ход игрока player из лунки pit (0..5).
  // Порядок посева относительно игрока:
  // свои лунки слева направо -> свой калах -> лунки противника справа налево.
  bool makeMove(int player, int pit, MoveInfo& info, std::string& err) {
    info = MoveInfo();

    if (player < 0 || player > 1 || pit < 0 || pit >= PITS) {
      err = "Неверный номер лунки";
      return false;
    }
    if (pits[player][pit] <= 0) {
      err = "Эта лунка пустая";
      return false;
    }

    int opponent = 1 - player;
    int stones = pits[player][pit];
    pits[player][pit] = 0;

    // 13 позиций: 0..5 свои лунки, 6 свой калах, 7..12 лунки противника.
    // Калах противника в список не входит, туда камни не кладутся.
    int pos = pit;
    int lastPos = -1;

    while (stones > 0) {
      pos = (pos + 1) % (PITS * 2 + 1);

      if (pos < PITS) {
        pits[player][pos]++;
      }
      else if (pos == PITS) {
        store[player]++;
      }
      else {
        int oppPit = PITS * 2 - pos; // 7->5, 8->4, ..., 12->0
        pits[opponent][oppPit]++;
      }

      lastPos = pos;
      stones--;
    }

    // Последний камень попал в свой калах — игрок ходит ещё раз.
    if (lastPos == PITS) {
      info.again = true;
      return true;
    }

    // Последний камень попал в свою пустую лунку — захват противоположной.
    if (lastPos >= 0 && lastPos < PITS && pits[player][lastPos] == 1) {
      int oppositePit = PITS - 1 - lastPos;
      if (pits[opponent][oppositePit] > 0) {
        info.capture = true;
        info.captured = pits[opponent][oppositePit] + pits[player][lastPos];
        store[player] += info.captured;
        pits[player][lastPos] = 0;
        pits[opponent][oppositePit] = 0;
      }
    }

    return true;
  }

  std::string serialize(int turn) const {
    std::ostringstream oss;
    oss << "STATE";
    for (int i = 0; i < PITS; ++i) oss << ' ' << pits[0][i];
    oss << ' ' << store[0];
    for (int i = 0; i < PITS; ++i) oss << ' ' << pits[1][i];
    oss << ' ' << store[1];
    oss << ' ' << (turn + 1);
    return oss.str();
  }
};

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

class GameSession {
  SOCKET fds[2];
  KalahBoard board;

  void sendState(int turn) {
    std::string s = board.serialize(turn);
    sendLine(fds[0], s);
    sendLine(fds[1], s);
  }

  void sendFinish() {
    if (board.store[0] > board.store[1]) {
      sendLine(fds[0], "WIN");
      sendLine(fds[1], "LOSE");
    }
    else if (board.store[1] > board.store[0]) {
      sendLine(fds[0], "LOSE");
      sendLine(fds[1], "WIN");
    }
    else {
      sendLine(fds[0], "DRAW");
      sendLine(fds[1], "DRAW");
    }
  }

public:
  GameSession(SOCKET a, SOCKET b) {
    fds[0] = a;
    fds[1] = b;
  }

  void run() {
    int turn = 0;

    sendLine(fds[0], "START 1");
    sendLine(fds[1], "START 2");

    while (true) {
      if (board.sideEmpty(0) || board.sideEmpty(1)) {
        board.collectRest();
        sendState(turn);
        sendFinish();
        break;
      }

      int cur = turn;
      int opp = 1 - turn;

      sendState(turn);
      sendLine(fds[cur], "YOUR_TURN");
      sendLine(fds[opp], "WAIT");

      while (true) {
        std::string line;
        if (!recvLine(fds[cur], line)) {
          sendLine(fds[opp], "OPPONENT_DISCONNECTED");
          closesocket(fds[0]);
          closesocket(fds[1]);
          return;
        }

        std::istringstream iss(line);
        std::string cmd;
        int pit;
        iss >> cmd >> pit;

        if (cmd != "MOVE" || pit < 1 || pit > PITS) {
          sendLine(fds[cur], "ERROR Формат хода: MOVE 1..6");
          sendLine(fds[cur], "YOUR_TURN");
          continue;
        }

        MoveInfo info;
        std::string err;
        if (!board.makeMove(cur, pit - 1, info, err)) {
          sendLine(fds[cur], "ERROR " + err);
          sendLine(fds[cur], "YOUR_TURN");
          continue;
        }

        std::ostringstream a, b;
        a << "MOVE_RESULT " << pit << ' ' << (info.again ? 1 : 0)
          << ' ' << (info.capture ? 1 : 0) << ' ' << info.captured;
        b << "OPP_MOVE " << (cur + 1) << ' ' << pit << ' ' << (info.again ? 1 : 0)
          << ' ' << (info.capture ? 1 : 0) << ' ' << info.captured;
        sendLine(fds[cur], a.str());
        sendLine(fds[opp], b.str());

        if (board.sideEmpty(0) || board.sideEmpty(1)) {
          board.collectRest();
          sendState(turn);
          sendFinish();
          closesocket(fds[0]);
          closesocket(fds[1]);
          return;
        }

        if (!info.again) turn = opp;
        break;
      }
    }

    closesocket(fds[0]);
    closesocket(fds[1]);
  }
};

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

  std::cout << "╔══════════════════════════════════════╗\n";
  std::cout << "║      КАЛАХ / BANTUMI — СЕРВЕР      ║\n";
  std::cout << "╚══════════════════════════════════════╝\n";
  std::cout << "[Server] Слушаю порт " << port << "...\n";

  while (true) {
    SOCKET fds[2] = { INVALID_SOCKET, INVALID_SOCKET };

    for (int i = 0; i < 2; ++i) {
      sockaddr_in cliAddr{};
      socklen_t cliLen = sizeof(cliAddr);
      SOCKET fd = accept(listenFd, (sockaddr*)&cliAddr, &cliLen);
      if (fd == INVALID_SOCKET) {
        std::cerr << "accept() failed: " << WSAGetLastError() << std::endl;
        --i;
        continue;
      }

      fds[i] = fd;
      std::cout << "[Server] Подключился игрок " << (i + 1)
                << " (" << inet_ntoa(cliAddr.sin_addr) << ")\n";

      if (i == 0)
        sendLine(fd, "WAIT Ожидаем второго игрока...");
    }

    std::cout << "[Server] Оба игрока подключены. Начинаем игру.\n";
    std::thread([a = fds[0], b = fds[1]]() {
      GameSession session(a, b);
      session.run();
      std::cout << "[Server] Игра завершена.\n";
    }).detach();
  }

  closesocket(listenFd);
  WSACleanup();
  return 0;
}
