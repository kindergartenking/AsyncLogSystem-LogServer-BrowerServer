#include <iostream>
#include <string>
#include <fstream>
#include <cstring>
#include <vector>
#include <algorithm>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#pragma comment(lib, "ws2_32.lib")

const int PORT = 8091;
const std::string SERVER_IP = "127.0.0.1";
const int BUFFER_SIZE = 4096;
const int MAX_CONNECTIONS = 10;
const std::string LOGS_BASE_PATH = "..\\AsyncLogSystemServer\\LogServer\\logs";

struct FileInfo {
    std::string name;
    bool isDirectory;
    std::string fullPath;
};

std::string urlDecode(const std::string& str) {
    std::string result;
    for (size_t i = 0; i < str.length(); ++i) {
        if (str[i] == '%' && i + 2 < str.length()) {
            int hex;
            sscanf(str.substr(i + 1, 2).c_str(), "%x", &hex);
            result += static_cast<char>(hex);
            i += 2;
        } else if (str[i] == '+') {
            result += ' ';
        } else {
            result += str[i];
        }
    }
    return result;
}

std::string urlEncode(const std::string& str) {
    std::string result;
    for (char c : str) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/') {
            result += c;
        } else {
            result += '%';
            char hex[3];
            sprintf(hex, "%02X", static_cast<unsigned char>(c));
            result += hex;
        }
    }
    return result;
}

std::vector<FileInfo> listDirectory(const std::string& path) {
    std::vector<FileInfo> files;
    WIN32_FIND_DATAA findData;
    HANDLE hFind;
    
    std::string searchPath = path + "\\*";
    hFind = FindFirstFileA(searchPath.c_str(), &findData);
    
    if (hFind == INVALID_HANDLE_VALUE) {
        return files;
    }
    
    do {
        std::string name = findData.cFileName;
        if (name != "." && name != "..") {
            FileInfo info;
            info.name = name;
            info.isDirectory = (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            info.fullPath = path + "\\" + name;
            files.push_back(info);
        }
    } while (FindNextFileA(hFind, &findData) != 0);
    
    FindClose(hFind);
    
    std::sort(files.begin(), files.end(), [](const FileInfo& a, const FileInfo& b) {
        if (a.isDirectory != b.isDirectory) {
            return a.isDirectory > b.isDirectory;
        }
        return a.name < b.name;
    });
    
    return files;
}

std::string readFileContent(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) {
        return "";
    }
    
    std::string content((std::istreambuf_iterator<char>(file)),
                       std::istreambuf_iterator<char>());
    file.close();
    return content;
}

std::string buildHTTPResponse(const std::string& content, const std::string& contentType = "text/html", const std::string& filename = "") {
    std::string response = "HTTP/1.1 200 OK\r\n";
    response += "Content-Type: " + contentType + "\r\n";
    response += "Content-Length: " + std::to_string(content.length()) + "\r\n";
    if (!filename.empty()) {
        response += "Content-Disposition: attachment; filename=\"" + filename + "\"\r\n";
    }
    response += "Connection: close\r\n";
    response += "Server: CppHTTPServer/1.0\r\n";
    response += "\r\n";
    response += content;
    return response;
}

std::string buildErrorResponse(int statusCode, const std::string& statusText, const std::string& message) {
    std::string body = "<html><body><h1>" + std::to_string(statusCode) + " " + statusText + "</h1><p>" + message + "</p></body></html>";
    return buildHTTPResponse(body);
}

std::string buildDirectoryListingHTML(const std::string& currentPath, const std::vector<FileInfo>& files) {
    std::string html = "<!DOCTYPE html>\n";
    html += "<html lang=\"zh-CN\">\n";
    html += "<head>\n";
    html += "    <meta charset=\"UTF-8\">\n";
    html += "    <meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n";
    html += "    <title>日志文件浏览</title>\n";
    html += "    <style>\n";
    html += "        * { margin: 0; padding: 0; box-sizing: border-box; font-family: 'Segoe UI', 'Microsoft YaHei', sans-serif; }\n";
    html += "        body { min-height: 100vh; background: linear-gradient(135deg, #667eea 0%, #764ba2 100%); padding: 20px; }\n";
    html += "        .container { background: rgba(255, 255, 255, 0.95); border-radius: 20px; padding: 40px; box-shadow: 0 20px 60px rgba(0, 0, 0, 0.3); max-width: 900px; margin: 0 auto; }\n";
    html += "        h1 { text-align: center; color: #333; margin-bottom: 30px; font-size: 28px; }\n";
    html += "        .path { background: #f5f5f5; padding: 15px; border-radius: 10px; margin-bottom: 20px; font-size: 14px; color: #666; }\n";
    html += "        .file-list { list-style: none; }\n";
    html += "        .file-item { padding: 15px; border-bottom: 1px solid #eee; display: flex; align-items: center; transition: all 0.3s; }\n";
    html += "        .file-item:hover { background: #f9f9f9; }\n";
    html += "        .file-item a { text-decoration: none; color: #333; flex: 1; display: flex; align-items: center; }\n";
    html += "        .icon { width: 40px; height: 40px; margin-right: 15px; display: flex; align-items: center; justify-content: center; font-size: 24px; }\n";
    html += "        .folder-icon { color: #667eea; }\n";
    html += "        .file-icon { color: #764ba2; }\n";
    html += "        .back-btn { display: inline-block; padding: 10px 20px; background: linear-gradient(135deg, #667eea 0%, #764ba2 100%); color: white; text-decoration: none; border-radius: 8px; margin-right: 10px; margin-bottom: 20px; transition: all 0.3s; }\n";
    html += "        .back-btn:hover { transform: translateY(-2px); box-shadow: 0 5px 15px rgba(102, 126, 234, 0.4); }\n";
    html += "        .home-btn { display: inline-block; padding: 10px 20px; background: #f0f0f0; color: #333; text-decoration: none; border-radius: 8px; margin-bottom: 20px; transition: all 0.3s; }\n";
    html += "        .home-btn:hover { background: #e0e0e0; transform: translateY(-2px); }\n";
    html += "        .empty { text-align: center; padding: 40px; color: #999; font-size: 16px; }\n";
    html += "        .checkbox { width: 20px; height: 20px; margin-right: 15px; cursor: pointer; }\n";
    html += "        .download-section { margin-top: 30px; padding-top: 20px; border-top: 2px solid #eee; text-align: center; }\n";
    html += "        .download-btn { padding: 15px 40px; background: linear-gradient(135deg, #667eea 0%, #764ba2 100%); color: white; border: none; border-radius: 12px; font-size: 16px; font-weight: 600; cursor: pointer; transition: all 0.3s; }\n";
    html += "        .download-btn:hover { transform: translateY(-2px); box-shadow: 0 10px 25px rgba(102, 126, 234, 0.4); }\n";
    html += "        .download-btn:disabled { background: #ccc; cursor: not-allowed; transform: none; box-shadow: none; }\n";
    html += "        .downloaded-section { margin-top: 30px; padding: 20px; background: #f9f9f9; border-radius: 10px; }\n";
    html += "        .downloaded-title { font-size: 18px; font-weight: 600; color: #333; margin-bottom: 15px; }\n";
    html += "        .downloaded-list { list-style: none; }\n";
    html += "        .downloaded-item { padding: 12px; background: white; margin-bottom: 8px; border-radius: 8px; display: flex; align-items: center; justify-content: space-between; }\n";
    html += "        .downloaded-item:hover { background: #f0f0f0; }\n";
    html += "        .downloaded-item-name { flex: 1; font-size: 14px; color: #333; }\n";
    html += "        .downloaded-item-time { font-size: 12px; color: #999; }\n";
    html += "        .downloaded-empty { text-align: center; color: #999; font-size: 14px; padding: 20px; }\n";
    html += "        .clear-btn { padding: 8px 16px; background: #ff6b6b; color: white; border: none; border-radius: 6px; cursor: pointer; font-size: 14px; margin-left: 10px; transition: all 0.3s; }\n";
    html += "        .clear-btn:hover { background: #ff5252; }\n";
    html += "    </style>\n";
    html += "</head>\n";
    html += "<body>\n";
    html += "    <div class=\"container\">\n";
    html += "        <h1>📁 日志文件浏览</h1>\n";
    html += "        <a href=\"/\" class=\"home-btn\">🏠 返回主页</a>\n";
    
    if (currentPath != "/logs") {
        std::string parentPath = currentPath.substr(0, currentPath.rfind('/'));
        if (parentPath.empty()) parentPath = "/logs";
        html += "        <a href=\"" + parentPath + "\" class=\"back-btn\">⬅️ 返回上级</a>\n";
    }
    
    html += "        <div class=\"path\">当前位置: " + currentPath + "</div>\n";
    
    if (files.empty()) {
        html += "        <div class=\"empty\">此目录为空</div>\n";
    } else {
        html += "        <ul class=\"file-list\">\n";
        for (const auto& file : files) {
            std::string encodedPath = urlEncode(currentPath + "/" + file.name);
            std::string icon = file.isDirectory ? "📁" : "📄";
            std::string iconClass = file.isDirectory ? "folder-icon" : "file-icon";
            html += "            <li class=\"file-item\">\n";
            
            if (!file.isDirectory && file.name.find(".log") != std::string::npos) {
                html += "                <input type=\"checkbox\" class=\"checkbox\" data-path=\"" + encodedPath + "\" data-name=\"" + file.name + "\">\n";
            }
            
            html += "                <a href=\"" + encodedPath + "\">\n";
            html += "                    <span class=\"icon " + iconClass + "\">" + icon + "</span>\n";
            html += "                    <span>" + file.name + "</span>\n";
            html += "                </a>\n";
            html += "            </li>\n";
        }
        html += "        </ul>\n";
        html += "        <div class=\"download-section\">\n";
        html += "            <button class=\"download-btn\" id=\"downloadBtn\" disabled>📥 下载选中的日志</button>\n";
        html += "        </div>\n";
        html += "        <div class=\"downloaded-section\">\n";
        html += "            <div style=\"display: flex; align-items: center; justify-content: space-between; margin-bottom: 15px;\">\n";
        html += "                <span class=\"downloaded-title\">📥 已下载的日志</span>\n";
        html += "                <button class=\"clear-btn\" id=\"clearBtn\">🗑️ 清空</button>\n";
        html += "            </div>\n";
        html += "            <ul class=\"downloaded-list\" id=\"downloadedList\">\n";
        html += "                <li class=\"downloaded-empty\">暂无已下载的日志</li>\n";
        html += "            </ul>\n";
        html += "        </div>\n";
    }
    
    html += "    </div>\n";
    html += "    <script src=\"https://cdnjs.cloudflare.com/ajax/libs/jszip/3.10.1/jszip.min.js\"></script>\n";
    html += "    <script>\n";
    html += "        const checkboxes = document.querySelectorAll('.checkbox');\n";
    html += "        const downloadBtn = document.getElementById('downloadBtn');\n";
    html += "        const clearBtn = document.getElementById('clearBtn');\n";
    html += "        const downloadedList = document.getElementById('downloadedList');\n";
    html += "        \n";
    html += "        let downloadedFiles = JSON.parse(localStorage.getItem('downloadedFiles') || '[]');\n";
    html += "        updateDownloadedList();\n";
    html += "        \n";
    html += "        checkboxes.forEach(checkbox => {\n";
    html += "            checkbox.addEventListener('change', updateDownloadButton);\n";
    html += "        });\n";
    html += "        \n";
    html += "        clearBtn.addEventListener('click', clearDownloadedList);\n";
    html += "        \n";
    html += "        function updateDownloadButton() {\n";
    html += "            const checkedBoxes = document.querySelectorAll('.checkbox:checked');\n";
    html += "            downloadBtn.disabled = checkedBoxes.length === 0;\n";
    html += "            downloadBtn.textContent = checkedBoxes.length > 0 ? '📥 下载选中的日志 (' + checkedBoxes.length + ')' : '📥 下载选中的日志';\n";
    html += "        }\n";
    html += "        \n";
    html += "        function updateDownloadedList() {\n";
    html += "            if (downloadedFiles.length === 0) {\n";
    html += "                downloadedList.innerHTML = '<li class=\"downloaded-empty\">暂无已下载的日志</li>';\n";
    html += "            } else {\n";
    html += "                downloadedList.innerHTML = '';\n";
    html += "                downloadedFiles.forEach(file => {\n";
    html += "                    const li = document.createElement('li');\n";
    html += "                    li.className = 'downloaded-item';\n";
    html += "                    li.innerHTML = '<span class=\"downloaded-item-name\">📄 ' + file.name + '</span><span class=\"downloaded-item-time\">' + file.time + '</span>';\n";
    html += "                    downloadedList.appendChild(li);\n";
    html += "                });\n";
    html += "            }\n";
    html += "        }\n";
    html += "        \n";
    html += "        function addToDownloadedList(files) {\n";
    html += "            const now = new Date();\n";
    html += "            const timeStr = now.getFullYear() + '-' + String(now.getMonth() + 1).padStart(2, '0') + '-' + String(now.getDate()).padStart(2, '0') + ' ' + String(now.getHours()).padStart(2, '0') + ':' + String(now.getMinutes()).padStart(2, '0');\n";
    html += "            files.forEach(file => {\n";
    html += "                downloadedFiles.push({\n";
    html += "                    name: file,\n";
    html += "                    time: timeStr\n";
    html += "                });\n";
    html += "            });\n";
    html += "            localStorage.setItem('downloadedFiles', JSON.stringify(downloadedFiles));\n";
    html += "            updateDownloadedList();\n";
    html += "        }\n";
    html += "        \n";
    html += "        function clearDownloadedList() {\n";
    html += "            if (confirm('确定要清空已下载列表吗？')) {\n";
    html += "                downloadedFiles = [];\n";
    html += "                localStorage.setItem('downloadedFiles', JSON.stringify(downloadedFiles));\n";
    html += "                updateDownloadedList();\n";
    html += "            }\n";
    html += "        }\n";
    html += "        \n";
    html += "        downloadBtn.addEventListener('click', async function() {\n";
    html += "            const checkedBoxes = document.querySelectorAll('.checkbox:checked');\n";
    html += "            \n";
    html += "            if (checkedBoxes.length === 0) return;\n";
    html += "            \n";
    html += "            downloadBtn.disabled = true;\n";
    html += "            downloadBtn.textContent = '⏳ 正在打包...';\n";
    html += "            \n";
    html += "            try {\n";
    html += "                const zip = new JSZip();\n";
    html += "                \n";
    html += "                for (const checkbox of checkedBoxes) {\n";
    html += "                    const path = checkbox.getAttribute('data-path');\n";
    html += "                    const name = checkbox.getAttribute('data-name');\n";
    html += "                    const response = await fetch(path);\n";
    html += "                    const content = await response.text();\n";
    html += "                    zip.file(name, content);\n";
    html += "                }\n";
    html += "                \n";
    html += "                const zipBlob = await zip.generateAsync({type: 'blob'});\n";
    html += "                const link = document.createElement('a');\n";
    html += "                link.href = URL.createObjectURL(zipBlob);\n";
    html += "                link.download = 'logs.zip';\n";
    html += "                document.body.appendChild(link);\n";
    html += "                link.click();\n";
                html += "                document.body.removeChild(link);\n";
                html += "                \n";
                html += "                setTimeout(() => {\n";
                html += "                    URL.revokeObjectURL(link.href);\n";
                html += "                    const fileNames = Array.from(checkedBoxes).map(cb => cb.getAttribute('data-name'));\n";
                html += "                    addToDownloadedList(fileNames);\n";
                html += "                    downloadBtn.disabled = false;\n";
                html += "                    updateDownloadButton();\n";
                html += "                }, 2000);\n";
    html += "            } catch (error) {\n";
    html += "                console.error('打包下载失败:', error);\n";
    html += "                alert('打包下载失败，请重试');\n";
    html += "                downloadBtn.disabled = false;\n";
    html += "                updateDownloadButton();\n";
    html += "            }\n";
    html += "        });\n";
    html += "    </script>\n";
    html += "</body>\n";
    html += "</html>\n";
    
    return html;
}

std::string buildJSONResponse(bool success, const std::string& message, int uploadedCount = 0) {
    std::string json = "{";
    json += "\"success\": " + std::string(success ? "true" : "false") + ",";
    json += "\"message\": \"" + message + "\"";
    if (uploadedCount > 0) {
        json += ",\"uploadedCount\": " + std::to_string(uploadedCount);
    }
    json += "}";
    return buildHTTPResponse(json, "application/json");
}

void handleFileUpload(SOCKET clientSocket, const char* requestBuffer, int requestSize) {
    std::string request(requestBuffer, requestSize);
    
    size_t contentLengthPos = request.find("Content-Length:");
    if (contentLengthPos == std::string::npos) {
        std::string response = buildJSONResponse(false, "Missing Content-Length");
        send(clientSocket, response.c_str(), response.length(), 0);
        closesocket(clientSocket);
        return;
    }
    
    size_t contentLengthStart = contentLengthPos + 16;
    size_t contentLengthEnd = request.find("\r\n", contentLengthStart);
    if (contentLengthEnd == std::string::npos) {
        std::string response = buildJSONResponse(false, "Invalid Content-Length format");
        send(clientSocket, response.c_str(), response.length(), 0);
        closesocket(clientSocket);
        return;
    }
    
    int contentLength = std::stoi(request.substr(contentLengthStart, contentLengthEnd - contentLengthStart));
    
    size_t headerEnd = request.find("\r\n\r\n");
    if (headerEnd == std::string::npos) {
        std::string response = buildJSONResponse(false, "Invalid request format");
        send(clientSocket, response.c_str(), response.length(), 0);
        closesocket(clientSocket);
        return;
    }
    
    size_t bodyStart = headerEnd + 4;
    std::string body = request.substr(bodyStart);
    
    std::cout << "=== DEBUG INFO ===" << std::endl;
    std::cout << "Request length: " << request.length() << std::endl;
    std::cout << "Body length: " << body.length() << std::endl;
    std::cout << "Body preview (first 500 chars): " << body.substr(0, std::min(size_t(500), body.length())) << std::endl;
    std::cout << "================" << std::endl;
    
    size_t boundaryPos = request.find("boundary=");
    if (boundaryPos == std::string::npos) {
        std::string response = buildJSONResponse(false, "Missing boundary");
        send(clientSocket, response.c_str(), response.length(), 0);
        closesocket(clientSocket);
        return;
    }
    
    size_t boundaryStart = boundaryPos + 9;
    size_t boundaryEnd = request.find("\r\n", boundaryStart);
    if (boundaryEnd == std::string::npos) {
        std::string response = buildJSONResponse(false, "Invalid boundary format");
        send(clientSocket, response.c_str(), response.length(), 0);
        closesocket(clientSocket);
        return;
    }
    
    std::string boundary = "--" + request.substr(boundaryStart, boundaryEnd - boundaryStart);
    
    std::cout << "Boundary: " << boundary << std::endl;
    
    std::string hostname;
    std::string projectname;
    std::vector<std::pair<std::string, std::string>> files;
    
    size_t pos = 0;
    while (pos < body.length()) {
        size_t partStart = body.find(boundary, pos);
        if (partStart == std::string::npos) {
            std::cout << "No more parts found at position " << pos << std::endl;
            break;
        }
        
        size_t partEnd = body.find(boundary, partStart + boundary.length());
        if (partEnd == std::string::npos) {
            std::cout << "No end boundary found for part starting at " << partStart << std::endl;
            break;
        }
        
        std::string part = body.substr(partStart, partEnd - partStart);
        std::cout << "Processing part (length: " << part.length() << "): " << part.substr(0, std::min(size_t(200), part.length())) << std::endl;
        
        size_t namePos = part.find("name=\"");
        std::cout << "namePos: " << namePos << " (npos=" << std::string::npos << ")" << std::endl;
        
        if (namePos != std::string::npos) {
            size_t nameStart = namePos + 6;
            size_t nameEnd = part.find("\"", nameStart);
            std::cout << "nameStart: " << nameStart << ", nameEnd: " << nameEnd << std::endl;
            
            if (nameEnd != std::string::npos) {
                std::string fieldName = part.substr(nameStart, nameEnd - nameStart);
                std::cout << "fieldName: " << fieldName << std::endl;
                
                size_t contentStart = part.find("\r\n\r\n", nameEnd);
                std::cout << "contentStart: " << contentStart << std::endl;
                
                if (contentStart != std::string::npos) {
                    contentStart += 4;
                    size_t contentEnd = part.length() - 2;
                    std::cout << "contentEnd: " << contentEnd << ", part.length(): " << part.length() << std::endl;
                    
                    if (contentEnd > contentStart) {
                        std::string content = part.substr(contentStart, contentEnd - contentStart);
                        std::cout << "content length: " << content.length() << ", content: '" << content << "'" << std::endl;
                        
                        if (fieldName == "hostname") {
                            hostname = content;
                            std::cout << "Found hostname: " << hostname << std::endl;
                        } else if (fieldName == "projectname") {
                            projectname = content;
                            std::cout << "Found projectname: " << projectname << std::endl;
                        } else if (fieldName == "files") {
                            size_t filenamePos = part.find("filename=\"");
                            if (filenamePos != std::string::npos) {
                                size_t filenameStart = filenamePos + 10;
                                size_t filenameEnd = part.find("\"", filenameStart);
                                if (filenameEnd != std::string::npos) {
                                    std::string filename = part.substr(filenameStart, filenameEnd - filenameStart);
                                    files.push_back({filename, content});
                                    std::cout << "Found file: " << filename << " (" << content.length() << " bytes)" << std::endl;
                                }
                            }
                        }
                    } else {
                        std::cout << "contentEnd <= contentStart, skipping" << std::endl;
                    }
                }
            }
        }
        
        pos = partEnd;
    }
    
    if (hostname.empty() || projectname.empty()) {
        std::cout << "Error: Missing hostname or projectname" << std::endl;
        std::cout << "Hostname: '" << hostname << "'" << std::endl;
        std::cout << "Projectname: '" << projectname << "'" << std::endl;
        std::string response = buildJSONResponse(false, "Missing hostname or projectname");
        send(clientSocket, response.c_str(), response.length(), 0);
        closesocket(clientSocket);
        return;
    }
    
    if (files.empty()) {
        std::string response = buildJSONResponse(false, "No files uploaded");
        send(clientSocket, response.c_str(), response.length(), 0);
        closesocket(clientSocket);
        return;
    }
    
    std::string targetDir = LOGS_BASE_PATH + "\\" + hostname + "\\" + projectname;
    std::cout << "Target directory: " << targetDir << std::endl;
    
    if (!CreateDirectoryA(targetDir.c_str(), NULL)) {
        DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS) {
            std::cerr << "Failed to create directory: " << targetDir << std::endl;
            std::string response = buildJSONResponse(false, "Failed to create directory");
            send(clientSocket, response.c_str(), response.length(), 0);
            closesocket(clientSocket);
            return;
        }
        std::cout << "Directory already exists: " << targetDir << std::endl;
    } else {
        std::cout << "Created directory: " << targetDir << std::endl;
    }
    
    int uploadedCount = 0;
    for (const auto& file : files) {
        std::string filePath = targetDir + "\\" + file.first;
        std::ofstream outFile(filePath, std::ios::binary);
        if (outFile.is_open()) {
            outFile.write(file.second.c_str(), file.second.length());
            outFile.close();
            uploadedCount++;
            std::cout << "Uploaded: " << file.first << " to " << filePath << std::endl;
        } else {
            std::cerr << "Failed to write file: " << filePath << std::endl;
        }
    }
    
    std::cout << "Upload completed: " << uploadedCount << " files uploaded" << std::endl;
    std::string response = buildJSONResponse(true, "Upload successful", uploadedCount);
    std::cout << "Sending response: " << response << std::endl;
    send(clientSocket, response.c_str(), response.length(), 0);
    closesocket(clientSocket);
}

void handleClientConnection(SOCKET clientSocket) {
    char buffer[BUFFER_SIZE];
    memset(buffer, 0, BUFFER_SIZE);
    
    int bytesReceived = recv(clientSocket, buffer, BUFFER_SIZE - 1, 0);
    if (bytesReceived <= 0) {
        std::cerr << "Error receiving data from client" << std::endl;
        closesocket(clientSocket);
        return;
    }
    
    std::string request(buffer);
    
    size_t methodEnd = request.find(' ');
    if (methodEnd == std::string::npos) {
        std::string response = buildErrorResponse(400, "Bad Request", "Invalid HTTP request format");
        send(clientSocket, response.c_str(), response.length(), 0);
        closesocket(clientSocket);
        return;
    }
    
    std::string method = request.substr(0, methodEnd);
    
    size_t contentLengthPos = request.find("Content-Length:");
    if (method == "POST" && contentLengthPos != std::string::npos) {
        size_t contentLengthStart = contentLengthPos + 16;
        size_t contentLengthEnd = request.find("\r\n", contentLengthStart);
        if (contentLengthEnd != std::string::npos) {
            int contentLength = std::stoi(request.substr(contentLengthStart, contentLengthEnd - contentLengthStart));
            size_t headerEnd = request.find("\r\n\r\n");
            if (headerEnd != std::string::npos) {
                size_t bodyStart = headerEnd + 4;
                size_t currentBodySize = bytesReceived - bodyStart;
                
                while (currentBodySize < contentLength) {
                    int additionalBytes = recv(clientSocket, buffer, BUFFER_SIZE - 1, 0);
                    if (additionalBytes <= 0) break;
                    request.append(buffer, additionalBytes);
                    currentBodySize += additionalBytes;
                }
            }
        }
    }
    
    size_t pathEnd = request.find(' ', methodEnd + 1);
    if (pathEnd == std::string::npos) {
        std::string response = buildErrorResponse(400, "Bad Request", "Invalid HTTP request format");
        send(clientSocket, response.c_str(), response.length(), 0);
        closesocket(clientSocket);
        return;
    }
    
    std::string path = request.substr(methodEnd + 1, pathEnd - methodEnd - 1);
    path = urlDecode(path);
    
    std::cout << "Request: " << method << " " << path << std::endl;
    
    std::string response;
    
    if (method == "POST" && path == "/upload") {
        handleFileUpload(clientSocket, request.c_str(), request.length());
        return;
    }
    
    if (path == "/" || path.empty()) {
        path = "/index.html";
    }
    
    if (path == "/logs" || path.substr(0, 5) == "/logs") {
        std::string relativePath = (path == "/logs") ? "" : path.substr(5);
        std::string absolutePath = LOGS_BASE_PATH + relativePath;
        
        DWORD attrs = GetFileAttributesA(absolutePath.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES) {
            response = buildErrorResponse(404, "Not Found", "The requested path was not found");
        } else if (attrs & FILE_ATTRIBUTE_DIRECTORY) {
            std::vector<FileInfo> files = listDirectory(absolutePath);
            std::string html = buildDirectoryListingHTML(path, files);
            response = buildHTTPResponse(html);
        } else {
            std::string fileContent = readFileContent(absolutePath);
            if (fileContent.empty()) {
                response = buildErrorResponse(500, "Internal Server Error", "Failed to read file");
            } else {
                std::string contentType = "text/plain";
                if (absolutePath.find(".html") != std::string::npos) {
                    contentType = "text/html";
                } else if (absolutePath.find(".css") != std::string::npos) {
                    contentType = "text/css";
                } else if (absolutePath.find(".js") != std::string::npos) {
                    contentType = "application/javascript";
                } else if (absolutePath.find(".log") != std::string::npos) {
                    contentType = "text/plain";
                }
                
                size_t lastSlash = absolutePath.rfind('\\');
                std::string filename = (lastSlash != std::string::npos) ? absolutePath.substr(lastSlash + 1) : absolutePath;
                response = buildHTTPResponse(fileContent, contentType, filename);
            }
        }
    } else {
        std::string filename = "." + path;
        std::string fileContent = readFileContent(filename);
        
        if (fileContent.empty()) {
            response = buildErrorResponse(404, "Not Found", "The requested file was not found on this server");
        } else {
            std::string contentType = "text/html";
            if (filename.find(".css") != std::string::npos) {
                contentType = "text/css";
            } else if (filename.find(".js") != std::string::npos) {
                contentType = "application/javascript";
            } else if (filename.find(".png") != std::string::npos) {
                contentType = "image/png";
            } else if (filename.find(".jpg") != std::string::npos || filename.find(".jpeg") != std::string::npos) {
                contentType = "image/jpeg";
            }
            response = buildHTTPResponse(fileContent, contentType);
        }
    }
    
    int bytesSent = send(clientSocket, response.c_str(), response.length(), 0);
    if (bytesSent < 0) {
        std::cerr << "Error sending response to client" << std::endl;
    }
    
    closesocket(clientSocket);
}

int main() {
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        std::cerr << "Failed to initialize Winsock" << std::endl;
        return 1;
    }
    
    SOCKET serverSocket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (serverSocket == INVALID_SOCKET) {
        std::cerr << "Failed to create socket" << std::endl;
        WSACleanup();
        return 1;
    }
    
    int opt = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));
    
    sockaddr_in serverAddr;
    memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = inet_addr(SERVER_IP.c_str());
    serverAddr.sin_port = htons(PORT);
    
    if (bind(serverSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        std::cerr << "Failed to bind to " << SERVER_IP << ":" << PORT << std::endl;
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }
    
    if (listen(serverSocket, MAX_CONNECTIONS) == SOCKET_ERROR) {
        std::cerr << "Failed to listen on socket" << std::endl;
        closesocket(serverSocket);
        WSACleanup();
        return 1;
    }
    
    std::cout << "HTTP Server is running on http://" << SERVER_IP << ":" << PORT << std::endl;
    std::cout << "Press Ctrl+C to stop the server" << std::endl;
    
    while (true) {
        sockaddr_in clientAddr;
        int clientAddrSize = sizeof(clientAddr);
        
        SOCKET clientSocket = accept(serverSocket, (sockaddr*)&clientAddr, &clientAddrSize);
        if (clientSocket == INVALID_SOCKET) {
            std::cerr << "Failed to accept client connection" << std::endl;
            continue;
        }
        
        char* clientIP = inet_ntoa(clientAddr.sin_addr);
        std::cout << "Connection accepted from: " << clientIP << std::endl;
        
        handleClientConnection(clientSocket);
    }
    
    closesocket(serverSocket);
    WSACleanup();
    
    return 0;
}