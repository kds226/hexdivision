#pragma once

// 索敌：为某个单元选出射程内、可见、最近的敌方有效单元。
// 平方距离比较，全程不开方；距离相等时取编号字典序较小者，保证结果确定。

#include <QVector>

#include "domain/battlefield.h"
#include "domain/unit.h"

// 视野判定。一期恒返回可见；二期接真实视野时替换实现，索敌代码不改。
class Visibility {
public:
    virtual ~Visibility() = default;
    virtual bool canSee(const Unit &observer, const Unit &target) const = 0;
};

// 一期使用的实现：全部可见。
class AlwaysVisible : public Visibility {
public:
    bool canSee(const Unit &observer, const Unit &target) const override;
};

class TargetSelector {
public:
    // 返回射程内最近的可见敌方单元；没有合格目标时返回 nullptr。
    static Unit *nearest(Unit &self, const QVector<Unit *> &all, const Battlefield &field,
                         const Visibility &visibility);
};
