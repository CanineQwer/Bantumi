/*
 * BANTUMI / KALAH - CLIENT (Windows, Winsock2)
 * Build with MSVC:
 *   cl /EHsc /std:c++17 /O2 kalah_client_ascii.cpp ws2_32.lib /Fe:client.exe
 * Build with MinGW:
 *   g++ -std=c++17 -O2 -o client.exe kalah_client_ascii.cpp -lws2_32
 * Run:
 *   client.exe [host] [port]
 */

#define WIN32_LEAN_AND_MEAN
#define _WINSOCK_DEPRECATED_NO_WARNINGS

#include <iostream>
#include <string>
#include <sstream>
#include <iomanip>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#pragma comment(lib, "ws2_32.lib")

static const int PIT_COUNT = 6;
static const int DEFAULT_PORT = 12345;

namespace C {
  const char* R   = "\033[0m";
  const char* B   = "\033[1m";
  const char* RED = "\033[31m";
  const char* GRN = "\033[32m";
  const char* YEL = "\033[33m";
  const char* CYN = "\033[36m";
  const char* GRY = "\033[90m";
  const char* WHT = "\033[97m";
}

static void enableVT() {
  HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD m = 0;
  GetConsoleMode(h, &m);
  SetConsoleMode(h, m | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
}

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

struct GameState {
  int current = 1;
  int store[2] = {0, 0};
  int pits[2][PIT_COUNT] = {};
  bool valid = false;
};

bool parseState(const std::string& line, GameState& st) {
  std::istringstream iss(line);
  std::string cmd;
  iss >> cmd;
  if (cmd != "STATE") return false;

  iss >> st.current;
  iss >> st.store[0];
  for (int i = 0; i < PIT_COUNT; ++i) iss >> st.pits[0][i];
  iss >> st.store[1];
  for (int i = 0; i < PIT_COUNT; ++i) iss >> st.pits[1][i];

  st.valid = !iss.fail();
  return st.valid;
}

void printSep() {
  std::cout << C::GRY << "  --------------------------------------------------\n" << C::R;
}

void printPit(int value) {
  std::cout << "[" << std::setw(2) << value << "]";
}

void printBoard(const GameState& st, int myPlayer) {
  int me = myPlayer - 1;
  int opp = 1 - me;

  std::cout << "\033[2J\033[H";
  printSep();
  std::cout << C::B << C::WHT << "  BANTUMI / KALAH" << C::R;
  std::cout << "    You: Player " << myPlayer;
  std::cout << "    Turn: Player " << st.current << "\n";
  printSep();

  std::cout << "\n";
  std::cout << "            Opponent pits\n";
  std::cout << "         6    5    4    3    2    1\n";
  std::cout << "      ";
  for (int i = PIT_COUNT - 1; i >= 0; --i) {
    printPit(st.pits[opp][i]);
    std::cout << " ";
  }
  std::cout << "\n\n";

  std::cout << "  Opp store " << std::setw(2) << st.store[opp]
            << "                         "
            << "Your store " << std::setw(2) << st.store[me] << "\n\n";

  std::cout << "      ";
  for (int i = 0; i < PIT_COUNT; ++i) {
    printPit(st.pits[me][i]);
    std::cout << " ";
  }
  std::cout << "\n";
  std::cout << "         1    2    3    4    5    6\n";
  std::cout << "             Your pits\n\n";

  std::cout << "  Rules: choose one of your non-empty pits, 1..6.\n";
  std::cout << "  Last stone in your store gives one more turn.\n";
  std::cout << "  Last stone in your empty pit captures opposite stones.\n\n";
}

int main(int argc, char* argv[]) {
  enableVT();

  WSADATA wsaData;
  if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
    std::cerr << "WSAStartup failed" << std::endl;
    return 1;
  }

  const char* host = "127.0.0.1";
  int port = DEFAULT_PORT;
  if (argc > 1) host = argv[1];
  if (argc > 2) port = std::stoi(argv[2]);

  std::cout << "\033[2J\033[H";
  std::cout << C::B << C::CYN;
  std::cout << "+--------------------------------------+\n";
  std::cout << "|          BANTUMI / KALAH            |\n";
  std::cout << "+--------------------------------------+\n";
  std::cout << C::R;
  std::cout << "  Connecting to " << host << ":" << port << "...\n\n";

  SOCKET fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd == INVALID_SOCKET) {
    std::cerr << "socket() failed: " << WSAGetLastError() << std::endl;
    WSACleanup();
    return 1;
  }

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  inet_pton(AF_INET, host, &addr.sin_addr);

  if (connect(fd, (sockaddr*)&addr, sizeof(addr)) == SOCKET_ERROR) {
    std::cerr << "connect() failed: " << WSAGetLastError() << std::endl;
    closesocket(fd);
    WSACleanup();
    return 1;
  }

  std::cout << C::GRN << "  Connected.\n" << C::R;

  int myPlayer = 0;
  GameState state;
  std::string line;

  while (recvLine(fd, line)) {
    std::istringstream iss(line);
    std::string cmd;
    iss >> cmd;

    if (cmd == "ROLE") {
      iss >> myPlayer;
      std::cout << "  You are Player " << myPlayer << ".\n";
    }
    else if (cmd == "WAIT") {
      std::string rest;
      std::getline(iss, rest);
      std::cout << C::GRY << "  [Server]" << rest << C::R << "\n";
    }
    else if (cmd == "START") {
      std::cout << C::B << "  Game started.\n" << C::R;
    }
    else if (cmd == "STATE") {
      parseState(line, state);
      if (myPlayer != 0) printBoard(state, myPlayer);
    }
    else if (cmd == "YOUR_TURN") {
      while (true) {
        std::cout << C::B << "  Your move" << C::R << " (pit 1..6): ";
        std::string inp;
        if (!std::getline(std::cin, inp)) {
          closesocket(fd);
          WSACleanup();
          return 0;
        }

        std::istringstream ii(inp);
        int pit;
        ii >> pit;
        if (ii.fail() || pit < 1 || pit > 6) {
          std::cout << C::RED << "  Bad input. Enter number from 1 to 6.\n" << C::R;
          continue;
        }

        sendLine(fd, "MOVE " + std::to_string(pit));
        break;
      }
    }
    else if (cmd == "MOVE_RESULT") {
      int extra = 0;
      int captured = 0;
      iss >> extra >> captured;
      if (captured > 0)
        std::cout << C::YEL << "  Captured stones: " << captured << "\n" << C::R;
      if (extra)
        std::cout << C::GRN << "  Extra turn!\n" << C::R;
    }
    else if (cmd == "OPPONENT_MOVE") {
      int pit = 0;
      int captured = 0;
      iss >> pit >> captured;
      std::cout << C::GRY << "  Opponent chose pit " << pit << ".\n" << C::R;
      if (captured > 0)
        std::cout << C::YEL << "  Opponent captured stones: " << captured << "\n" << C::R;
    }
    else if (cmd == "ERROR") {
      std::string rest;
      std::getline(iss, rest);
      std::cout << C::RED << "  Error:" << rest << "\n" << C::R;
    }
    else if (cmd == "WIN") {
      printBoard(state, myPlayer);
      std::cout << C::GRN << C::B << "  YOU WIN!\n" << C::R;
      break;
    }
    else if (cmd == "LOSE") {
      printBoard(state, myPlayer);
      std::cout << C::RED << C::B << "  YOU LOSE.\n" << C::R;
      break;
    }
    else if (cmd == "DRAW") {
      printBoard(state, myPlayer);
      std::cout << C::YEL << C::B << "  DRAW.\n" << C::R;
      break;
    }
    else if (cmd == "OPPONENT_DISCONNECTED") {
      std::cout << C::YEL << "  Opponent disconnected.\n" << C::R;
      break;
    }
  }

  closesocket(fd);
  WSACleanup();
  std::cout << "  Connection closed.\n";
  return 0;
}
