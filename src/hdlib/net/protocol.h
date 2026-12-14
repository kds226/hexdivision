#pragma once

// 联机报文协议。消息以「4 字节长度前缀 + 4 字节 CRC32 + JSON 正文」封装，正文带协议版本。
// 服务端与客户端共用本模块，彼此不直接依赖。

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include "domain/command.h"
#include "domain/snapshot.h"

namespace protocol {

// 协议版本（帧格式从 v2 起带 CRC32 校验）。双方不一致时拒绝连接，避免静默错配。
constexpr int kVersion = 2;

enum class MessageType {
    Hello,     // 客户端 → 主机：版本、阵营
    Welcome,   // 主机 → 客户端：是否接受、分配编号
    Snapshot,  // 主机 → 客户端：某一步的状态
    Command,   // 客户端 → 主机：指令
    Ack,       // 主机 → 客户端：指令/脚本回执
    Script,    // 客户端 → 主机：脚本与想定（带校验和）
    Deploy,    // 客户端 → 主机：开局手动部署列表（蓝方单位数组）
    Bye,       // 双向：关闭
};

// 把一条消息打包成可发送的帧（含长度前缀与 CRC32）。
QByteArray encodeFrame(MessageType type, const QJsonObject &payload);

// 数据校验和（CRC32），用于脚本/回放内容完整性核对（与帧头用的是同一个算法）。
quint32 checksumOf(const QByteArray &data);

// 从接收缓冲中取出一条完整帧。缓冲不足一帧时返回 false 且不改动缓冲；
// 取出一帧后从缓冲头部移除对应字节。
// 帧损坏（长度非法、CRC 不符、JSON 不完整、版本不匹配）时同样返回 false，
// 但会丢掉该坏帧；error 非空时写入原因，便于上层提示「数据被篡改或截断」。
// error 为空表示「还没有完整帧」，不是错误。
bool takeFrame(QByteArray *buffer, MessageType *type, QJsonObject *payload,
               QString *error = nullptr);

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
