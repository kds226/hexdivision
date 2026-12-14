#include "sim/scriptloader.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

#include "domain/weapon.h"

namespace {

QString sideName(Side side) {
    return side == Side::Red ? QStringLiteral("red") : QStringLiteral("blue");
}

bool parseSide(const QString &text, Side *out) {
    if (text == QLatin1String("red")) {
        *out = Side::Red;
        return true;
    }
    if (text == QLatin1String("blue")) {
        *out = Side::Blue;
        return true;
    }
    return false;
}

}  // namespace

LoadResult ScriptLoader::load(const QString &path, const Battlefield &field) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        LoadResult result;
        result.errors.append({-1, QString::fromUtf8("无法打开脚本文件：") + path});
        return result;
    }
    return parse(file.readAll(), field);
}

LoadResult ScriptLoader::parse(const QByteArray &json, const Battlefield &field) {
    LoadResult result;

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        result.errors.append(
            {-1, QString::fromUtf8("JSON 语法错误（偏移 %1）：%2")
                     .arg(parseError.offset)
                     .arg(parseError.errorString())});
        return result;
    }
    if (!doc.isObject()) {
        result.errors.append({-1, QString::fromUtf8("脚本根节点必须是对象")});
        return result;
    }

    const QJsonObject root = doc.object();

    // 造价上限
    const QJsonValue budgetValue = root.value(QStringLiteral("budget"));
    if (!budgetValue.isDouble()) {
        result.errors.append({-1, QString::fromUtf8("缺少 budget 字段或类型不为数字")});
        return result;
    }
    result.budget = budgetValue.toInt();

    // 经济系统开关：想定里写 "economy": false 就关掉矿场收入与增援采买。
    // 缺省为开，保持所有老脚本的行为不变。
    const QJsonValue economyValue = root.value(QStringLiteral("economy"));
    if (economyValue.isBool()) {
        result.economy = economyValue.toBool();
    }

    const QJsonValue unitsValue = root.value(QStringLiteral("units"));
    if (!unitsValue.isArray()) {
        result.errors.append({-1, QString::fromUtf8("缺少 units 数组")});
        return result;
    }

    const QJsonArray array = unitsValue.toArray();
    const WeaponRegistry &registry = WeaponRegistry::instance();

    // 第一层：逐条校验单元的字段、型号与半场
    for (int i = 0; i < array.size(); ++i) {
        const QJsonValue item = array.at(i);
        if (!item.isObject()) {
            result.errors.append({i, QString::fromUtf8("单元条目必须是对象")});
            continue;
        }
        const QJsonObject obj = item.toObject();

        ScriptUnit unit;

        const QJsonValue sideValue = obj.value(QStringLiteral("side"));
        if (!sideValue.isString() || !parseSide(sideValue.toString(), &unit.side)) {
            result.errors.append({i, QString::fromUtf8("side 必须是 red 或 blue")});
            continue;
        }

        const QJsonValue typeValue = obj.value(QStringLiteral("type"));
        const QJsonValue modelValue = obj.value(QStringLiteral("model"));
        if (!typeValue.isString() || !modelValue.isString()) {
            result.errors.append({i, QString::fromUtf8("type 与 model 必须是字符串")});
            continue;
        }
        unit.type = typeValue.toString();
        unit.model = modelValue.toString();

        const ModelSpec *spec = registry.find(unit.type, unit.model);
        if (spec == nullptr) {
            result.errors.append({i, QString::fromUtf8("未知型号 %1/%2").arg(unit.type, unit.model)});
            continue;
        }

        const QJsonValue xValue = obj.value(QStringLiteral("x"));
        const QJsonValue yValue = obj.value(QStringLiteral("y"));
        if (!xValue.isDouble() || !yValue.isDouble()) {
            result.errors.append({i, QString::fromUtf8("x 与 y 必须是数字")});
            continue;
        }
        unit.x = xValue.toDouble();
        unit.y = yValue.toDouble();

        if (!field.contains(Vec2{unit.x, unit.y})) {
            result.errors.append(
                {i, QString::fromUtf8("位置 (%1, %2) 超出战场范围").arg(unit.x).arg(unit.y)});
            continue;
        }
        if (!field.isInOwnHalf(unit.side, Vec2{unit.x, unit.y})) {
            result.errors.append({i, QString::fromUtf8("%1 方的单元位置 (%2, %3) 不在本方半场")
                                         .arg(sideName(unit.side))
                                         .arg(unit.x)
                                         .arg(unit.y)});
            continue;
        }

        // 以下字段可省略
        const QJsonValue speedValue = obj.value(QStringLiteral("speed"));
        unit.speed = speedValue.isDouble() ? speedValue.toDouble() : spec->maxSpeed;
        if (unit.speed < 0.0) {
            result.errors.append({i, QString::fromUtf8("speed 不能为负")});
            continue;
        }

        const QJsonValue headingValue = obj.value(QStringLiteral("heading"));
        unit.heading = headingValue.isDouble() ? headingValue.toDouble() : 0.0;

        const QJsonValue spawnValue = obj.value(QStringLiteral("spawnStep"));
        unit.spawnStep = spawnValue.isDouble() ? spawnValue.toInt() : 0;
        if (unit.spawnStep < 0) {
            result.errors.append({i, QString::fromUtf8("spawnStep 不能为负")});
            continue;
        }

        const QJsonValue ammoValue = obj.value(QStringLiteral("ammo"));
        unit.ammo = ammoValue.isDouble() ? ammoValue.toInt() : -1;

        const QJsonValue enduranceValue = obj.value(QStringLiteral("endurance"));
        unit.endurance = enduranceValue.isDouble() ? enduranceValue.toInt() : -1;

        if (unit.side == Side::Red) {
            result.redCost += spec->cost;
        } else {
            result.blueCost += spec->cost;
        }
        result.units.append(unit);
    }

    if (!result.errors.isEmpty()) {
        return result;
    }
    if (result.units.isEmpty()) {
        result.errors.append({-1, QString::fromUtf8("脚本中没有任何单元")});
        return result;
    }

    // 第二层：汇总校验造价。放在最后，以便一次给出双方总额而不是在第一个超额处中断。
    if (result.redCost > result.budget) {
        result.errors.append({-1, QString::fromUtf8("红方造价 %1 超过上限 %2")
                                      .arg(result.redCost)
                                      .arg(result.budget)});
    }
    if (result.blueCost > result.budget) {
        result.errors.append({-1, QString::fromUtf8("蓝方造价 %1 超过上限 %2")
                                      .arg(result.blueCost)
                                      .arg(result.budget)});
    }
    if (!result.errors.isEmpty()) {
        return result;
    }

    result.ok = true;
    return result;
}

int ScriptLoader::totalCost(const LoadResult &result) {
    return result.redCost + result.blueCost;
}
