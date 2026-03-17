#include "LogicSystem.h"
#include "const.h"
#include <string>
#include "CServer.h"
#include "utils.h"
#include <vector>
#include <json/json.h>
#include <fstream>
#include <mutex>
#include <filesystem>
#include <stdexcept>
#include <boost/filesystem.hpp>
#include "LogFileCache.h"
namespace fs = boost::filesystem;



LogicSystem::LogicSystem():_b_stop(false), _p_server(nullptr){
	RegisterCallBacks();
	_worker_thread = std::thread (&LogicSystem::DealMsg, this);
}

LogicSystem::~LogicSystem(){
	_b_stop = true;
	_consume.notify_one();
	_worker_thread.join();
}

void LogicSystem::PostMsgToQue(shared_ptr < LogicNode> msg) {
	std::unique_lock<std::mutex> unique_lk(_mutex);
	_msg_que.push(msg);
	//由0变为1则发送通知信号
	if (_msg_que.size() == 1) {
		unique_lk.unlock();
		_consume.notify_one();
	}
}


void LogicSystem::SetServer(std::shared_ptr<CServer> pserver) {
	_p_server = pserver;
}


void LogicSystem::DealMsg() {
	for (;;) {
		std::unique_lock<std::mutex> unique_lk(_mutex);
		//判断队列为空则用条件变量阻塞等待，并释放锁
		while (_msg_que.empty() && !_b_stop) {
			_consume.wait(unique_lk);
		}

		//判断是否为关闭状态，把所有逻辑执行完后则退出循环
		if (_b_stop ) {
			while (!_msg_que.empty()) {
				auto msg_node = _msg_que.front();
				cout << "recv_msg id  is " << msg_node->_recvnode->_msg_id << endl;
				auto call_back_iter = _fun_callbacks.find(msg_node->_recvnode->_msg_id);
				if (call_back_iter == _fun_callbacks.end()) {
					_msg_que.pop();
					continue;
				}
				call_back_iter->second(msg_node->_session, msg_node->_recvnode->_msg_id,
					std::string(msg_node->_recvnode->_data, msg_node->_recvnode->_cur_len));
				_msg_que.pop();
			}
			break;
		}

		//如果没有停服，且说明队列中有数据
		auto msg_node = _msg_que.front();
		cout << "recv_msg id  is " << msg_node->_recvnode->_msg_id << endl;
		auto call_back_iter = _fun_callbacks.find(msg_node->_recvnode->_msg_id);
		if (call_back_iter == _fun_callbacks.end()) {
			_msg_que.pop();
			std::cout << "msg id [" << msg_node->_recvnode->_msg_id << "] handler not found" << std::endl;
			continue;
		}
		call_back_iter->second(msg_node->_session, msg_node->_recvnode->_msg_id, 
			std::string(msg_node->_recvnode->_data, msg_node->_recvnode->_cur_len));
		_msg_que.pop();
	}
}

void LogicSystem::RegisterCallBacks() {
	_fun_callbacks[ID_RECEIVE_LOG] = std::bind(&LogicSystem::LogReceiveHandler, this,
		placeholders::_1, placeholders::_2, placeholders::_3);

	

}

//解析字符串
Json::Value parse_log_to_jsoncpp(const std::string& log_str) {
	Json::Value root; // JsonCpp 的 JSON 对象

	size_t pos = 0;
	while (pos < log_str.size()) {
		size_t start = log_str.find('[', pos);
		if (start == std::string::npos) break;

		size_t end = log_str.find(']', start);
		if (end == std::string::npos) break;

		std::string pair = log_str.substr(start + 1, end - start - 1);
		size_t colon_pos = pair.find(':');

		if (colon_pos != std::string::npos) {
			std::string key = pair.substr(0, colon_pos);
			std::string value = pair.substr(colon_pos + 1);
			root[key] = value; // 存入 JsonCpp 对象
		}

		pos = end + 1;
	}

	return root;
}

void LogicSystem::LogReceiveHandler(shared_ptr<CSession> session, const short& msg_id, const string& msg_data)
{
	//std::cout << msg_data <<std::endl;
	Json::Value root = parse_log_to_jsoncpp(msg_data);
	try {
		// 3. 校验必要字段
		if (!root.isMember("HostName") || !root.isMember("ProjectName") ||
			!root.isMember("LoggerName") || !root.isMember("StartTime")) {
			std::cerr << "Error: 日志JSON缺失必填字段！" << std::endl;
			return;
		}

		// 4. 提取关键字段
		std::string host_name = root["HostName"].asString();
		std::string project_name = root["ProjectName"].asString();
		std::string logger_name = root["LoggerName"].asString();
		std::string start_time = root["StartTime"].asString();

		// 5. 构造目录和文件路径
		fs::path log_dir = fs::current_path() / "logs" / host_name / project_name;
		std::string file_name = logger_name + "_" + start_time + ".log";
		fs::path log_file_path = log_dir / file_name;

		// 6. 线程安全：静态互斥锁（保护目录创建，避免多线程同时创建同一目录）
		static std::mutex dir_mutex;
		{
			std::lock_guard<std::mutex> lock(dir_mutex);
			if (!fs::exists(log_dir)) {
				fs::create_directories(log_dir);
			}
		}

		// 7. 从缓存获取文件句柄（核心优化！）
		auto stream = log_cache_.getFileStream(log_file_path);
		if (!stream || !stream->is_open()) {
			std::cerr << "Error: 无法获取日志文件句柄: " << log_file_path << std::endl;
			return;
		}

		// 8. 写入日志（无需手动关闭，缓存会管理）
		*stream << msg_data << std::endl;
		stream->flush(); // 确保数据写入磁盘（如果追求极致性能，可降低flush频率）

		// 9. 保留原有调试输出
		std::cout << "HostName: " << host_name << std::endl;
		std::cout << "LogLevel: " << (root.isMember("LogLevel") ? root["LogLevel"].asString() : "N/A") << std::endl;
		std::cout << "FileName: " << (root.isMember("FileName") ? root["FileName"].asString() : "N/A") << std::endl;
		std::cout << "日志已存储至: " << log_file_path << std::endl;

	}
	catch (const std::exception& e) {
		std::cerr << "LogReceiveHandler执行异常: " << e.what() << std::endl;
	}
}










