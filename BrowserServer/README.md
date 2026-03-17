# C++ HTTP 服务器

这是一个用C++开发的简单HTTP服务器，能够处理基本的HTTP请求并返回静态文件。

## 功能特性

1. **网络初始化**：正确初始化网络环境，创建并配置TCP socket
2. **监听连接**：监听指定IP（127.0.0.1）和端口（8091）上的HTTP连接请求
3. **请求解析**：读取并解析基础的HTTP请求信息
4. **文件服务**：从服务器程序所在目录读取index.html文件内容
5. **HTTP响应**：构建符合HTTP 1.1规范的响应，包括正确的响应头和文件内容
6. **错误处理**：实现基本的错误处理机制，包括文件读取失败、连接异常等情况
7. **多连接支持**：能够处理多个客户端连接请求

## 编译要求

### Windows系统

需要安装以下任一编译器：

1. **MinGW-w64**（推荐）
   - 下载地址：https://www.mingw-w64.org/
   - 安装后将bin目录添加到系统PATH环境变量

2. **Microsoft Visual C++**
   - 安装Visual Studio或Build Tools for Visual Studio
   - 使用Developer Command Prompt进行编译

3. **TDM-GCC**
   - 下载地址：https://jmeubank.github.io/tdm-gcc/

## 编译方法

### 使用MinGW-w64或TDM-GCC

```bash
g++ -std=c++11 -o http_server.exe http_server.cpp -lws2_32
```

### 使用Microsoft Visual C++

```bash
cl /EHsc /Fe:http_server.exe http_server.cpp ws2_32.lib
```

### 使用提供的编译脚本

```bash
build.bat
```

## 运行服务器

编译成功后，运行：

```bash
http_server.exe
```

服务器将在 `http://127.0.0.1:8091` 上启动。

## 测试服务器

1. 启动服务器后，在浏览器中访问：
   ```
   http://127.0.0.1:8091
   ```

2. 或者使用curl命令测试：
   ```bash
   curl http://127.0.0.1:8091
   ```

3. 服务器将返回index.html文件的内容

## 项目结构

```
BrowserServer/
├── http_server.cpp    # 服务器主程序
├── index.html         # 测试网页
├── build.bat          # 编译脚本
└── README.md          # 项目说明文档
```

## 技术实现

### 核心功能

- **Socket编程**：使用Winsock API进行网络通信
- **HTTP协议**：实现HTTP/1.1协议的基本功能
- **文件I/O**：读取本地文件并返回给客户端
- **错误处理**：完善的错误处理和日志记录

### 支持的文件类型

- HTML文件（text/html）
- CSS文件（text/css）
- JavaScript文件（application/javascript）
- 图片文件（image/png, image/jpeg）

### 错误处理

- 400 Bad Request：无效的HTTP请求格式
- 404 Not Found：请求的文件不存在
- 网络连接错误处理
- 文件读取错误处理

## 配置参数

可以在代码中修改以下常量来配置服务器：

```cpp
const int PORT = 8091;                    // 服务器端口
const std::string SERVER_IP = "127.0.0.1"; // 服务器IP地址
const int BUFFER_SIZE = 4096;             // 缓冲区大小
const int MAX_CONNECTIONS = 10;           // 最大连接数
```

## 注意事项

1. 确保防火墙允许8091端口的入站连接
2. 服务器会持续运行，按Ctrl+C可以停止
3. 默认情况下，服务器只处理静态文件请求
4. 对于生产环境，建议使用更成熟的HTTP服务器如nginx或Apache

## 故障排除

### 编译错误

如果遇到编译错误，请检查：
- 是否正确安装了C++编译器
- 编译器是否在系统PATH中
- 是否正确链接了ws2_32库（Windows）

### 运行错误

如果遇到运行错误，请检查：
- 端口8091是否被其他程序占用
- 防火墙设置是否正确
- index.html文件是否存在于程序目录中

## 许可证

本项目仅供学习和参考使用。