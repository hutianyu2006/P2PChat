# Steam Relay Chat

[简体中文|[English](README.md)]

一个在SteamNetworkSockets的基础上构建的实验性聊天室，采用受控泛洪中继机制。

## 功能特性

- **P2P 通信**: 使用 Steamworks P2P API 进行直接的点对点消息传递
- **受控泛洪中继**: 消息通过 TTL（生存时间）机制转发到所有连接的对等节点
- **消息去重**: 使用唯一消息 ID 防止消息循环
- **多对等节点支持**: 同时连接多个对等节点
- **持久化消息计数器**: 消息 ID 在重启后保持
- **协议格式**: 基于分隔符的自定义消息编码协议

## 协议格式

```
ZCZC|{messageID}|{TTL}|{originalSender}|{MIME}|{content}|NNNN
```

- **ZCZC**: 协议起始标记
- **messageID**: 唯一消息标识符（SteamID-计数器格式）
- **TTL**: 生存时间（每次中继递减，默认值：5）
- **originalSender**: 原始消息发送者的 SteamID
- **MIME**: 内容的 MIME 类型（例如：text/plain）
- **content**: 消息内容
- **NNNN**: 协议结束标记

## 系统要求

- 运行中的 Steam 客户端
- Steamworks SDK（包含在父目录中）
- 兼容 C++17 的编译器
- CMake 3.10 或更高版本

## 编译

### Windows (MinGW) (存在已知问题，弃用)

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

## 使用方法

### 主聊天应用程序

1. 启动应用程序：
```bash
./P2PChat
```

2. 程序会显示您的 SteamID，将其分享给对等节点。

3. 连接到对等节点：
```bash
/connect <SteamID>
```

4. 发送消息（会广播到所有已连接的对等节点）：
```bash
你好，世界！
```

5. 可用命令：
   - `/connect <SteamID>` - 连接到对等节点
   - `/peers` - 列出已连接的对等节点
   - `/status` - 显示中继状态
   - `/help` - 显示帮助信息
   - `/quit` 或 `/exit` - 退出程序

### 基准测试工具

测试 P2P 吞吐量：

```bash
./benchmark -t message.txt -i <目标SteamID>
```

参数：
- `-t <testFile>`: 测试载荷文件的路径
- `-i <steamID>`: 目标 SteamID（接收方）

## 工作原理

1. **消息创建**: 当您发送消息时，会为其分配唯一 ID 和默认 TTL
2. **广播**: 消息发送到所有已连接的对等节点
3. **消息接收**: 当对等节点接收到消息时：
   - 检查是否为重复消息（使用消息 ID 追踪）
   - 如果是新消息，显示该消息
   - TTL 递减并中继到其他对等节点（排除发送方）
4. **TTL 过期**: TTL ≤ 0 的消息不再继续中继

## 项目结构

- `main.cpp` - 带有中继逻辑的主 P2P 聊天应用程序
- `benchmark.cpp` - 用于测试 P2P 吞吐量的基准测试工具
- `CMakeLists.txt` - 构建配置
- `steam_appid.txt` - Steam App ID 配置（480 = Spacewar）

## 注意事项

- 使用 Steam AppID 480（Spacewar）进行测试
- 消息使用 `k_EP2PSendReliable` 模式发送，确保可靠传输
- 消息计数器持久化保存在 `message_counter.dat` 文件中
- 中继机制实现了带 TTL 的受控泛洪，防止无限循环

## 许可证

这是一个实验性项目。请确保遵守 Steamworks SDK 许可条款。