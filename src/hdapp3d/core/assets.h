#pragma once
#include <QString>
#include <QStringList>
#include <QFile>
#include <QCoreApplication>

static QString asset(const QString &rel)
{
    const QString app=QCoreApplication::applicationDirPath();
    const QStringList cands={ app+"/assets/"+rel, app+"/../../src/hdapp3d/assets/"+rel, app+"/../../../src/hdapp3d/assets/"+rel,
                              QStringLiteral("E:/hexdivision/src/hdapp3d/assets/")+rel };
    for (const QString &c : cands) if (QFile::exists(c)) return c;
    return cands.last();
}
