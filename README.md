# Steam Relay Chat

[English|[简体中文](README.zh-CN.md)]

An experimental chat room built on top of SteamNetworkSockets with controlled flooding relay mechanism.

## Features

- **P2P Communication**: Direct peer-to-peer messaging using Steamworks P2P API
- **Controlled Flooding Relay**: Messages are forwarded to all connected peers with TTL (Time To Live) mechanism
- **Message Deduplication**: Prevents message loops using unique message IDs
- **Multi-peer Support**: Connect to multiple peers simultaneously
- **Persistent Message Counter**: Message IDs are preserved across restarts
- **Protocol Format**: Custom protocol with delimiter-based message encoding

## Protocol Format

```
ZCZC|{messageID}|{TTL}|{originalSender}|{MIME}|{content}|NNNN
```

- **ZCZC**: Protocol start marker
- **messageID**: Unique message identifier (SteamID-Counter format)
- **TTL**: Time To Live (decrements with each relay, default: 5)
- **originalSender**: SteamID of the original message sender
- **MIME**: MIME type of the content (e.g., text/plain)
- **content**: Message content
- **NNNN**: Protocol end marker

## Requirements

- Steam client running
- Steamworks SDK (included in parent directory)
- C++17 compatible compiler
- CMake 3.10 or higher

## Building

### Windows (MinGW) (Abandoned with known issues)

```bash
mkdir build
cd build
cmake ..
make
```

### Windows (MSVC)

```bash
mkdir build
cd build
cmake ..
cmake --build .
```

### Linux

```bash
mkdir build-linux
cd build-linux
cmake ..
make
```

## Usage

### Main Chat Application

1. Start the application:
```bash
./P2PChat
```

2. Your SteamID will be displayed. Share it with peers.

3. Connect to a peer:
```bash
/connect <SteamID>
```

4. Send messages (will broadcast to all connected peers):
```bash
Hello, world!
```

5. Available commands:
   - `/connect <SteamID>` - Connect to a peer
   - `/peers` - List connected peers
   - `/status` - Show relay status
   - `/help` - Show help
   - `/quit` or `/exit` - Exit program

### Benchmark Tool

Test P2P throughput:

```bash
./benchmark -t message.txt -i <TargetSteamID>
```

Parameters:
- `-t <testFile>`: Path to the test payload file
- `-i <steamID>`: Target SteamID (receiver)

## How It Works

1. **Message Creation**: When you send a message, it's assigned a unique ID and default TTL
2. **Broadcasting**: The message is sent to all connected peers
3. **Message Reception**: When a peer receives a message:
   - Checks if it's a duplicate (using message ID tracking)
   - If new, displays the message
   - Decrements TTL and relays to other peers (excluding the sender)
4. **TTL Expiration**: Messages with TTL ≤ 0 are not relayed further

## Project Structure

- `main.cpp` - Main P2P chat application with relay logic
- `benchmark.cpp` - Benchmark tool for testing P2P throughput
- `CMakeLists.txt` - Build configuration
- `steam_appid.txt` - Steam App ID configuration (480 = Spacewar)

## Notes

- Uses Steam AppID 480 (Spacewar) for testing
- Messages are sent using `k_EP2PSendReliable` mode for guaranteed delivery
- Message counter is persisted in `message_counter.dat`
- The relay mechanism implements controlled flooding with TTL to prevent infinite loops

## License

This is an experimental project. Please ensure compliance with Steamworks SDK license terms. 