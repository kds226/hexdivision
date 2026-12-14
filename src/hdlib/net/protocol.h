#pragma once

// 联机报文协议。消息以「4 字节长度前缀 + JSON 正文」封装，正文带协议版本。
// 服务端与客户端共用本模块，彼此不直接依赖。

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include "domain/command.h"
#include "domain/snapshot.h"

namespace protocol {

// 协议版本。双方不一致时拒绝连接，避免静默错配。
constexpr int kVersion = 1;

enum class MessageType {
    Hello,     // 客户端 → 主机：版本、阵营
    Welcome,   // 主机 → 客户端：是否接受、分配编号
    Snapshot,  // 主机 → 客户端：某一步的状态
    Command,   // 客户端 → 主机：指令
    Ack,       // 主机 → 客户端：指令回执
    Deploy,    // 客户端 → 主机：开局部署列表（手动部署，不再由主机自动生成）
    Bye,       // 双向：关闭
};

// 把一条消息打包成可发送的帧（含长度前缀）。
QByteArray encodeFrame(MessageType type, const QJsonObject &payload);

// 从接收缓冲中取出一条完整帧。缓冲不足一帧时返回 false 且不改动缓冲；
// 取出一帧后从缓冲头部移除对应字节。
bool takeFrame(QByteArray *buffer, MessageType *type, QJsonObject *payload);

// 消息类型与会话语言之间的转换。
QString typeName(MessageType type);
bool typeFromName(const QString &name, MessageType *type);

// 业务对象与 JSON 之间的转换。
QJsonObject snapshotToJson(const Snapshot &snapshot);
bool jsonToSnapshot(const QJsonObject &object, Snapshot *snapshot);

QJsonObject commandToJson(const Command &command);
bool jsonToCommand(const QJsonObject &object, Command *command);

QJsonObject receiptToJson(const CommandReceipt &receipt);
bool jsonToReceipt(const QJsonObject &object, CommandReceipt *receipt);

}  // namespace protocol
