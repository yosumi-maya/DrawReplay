#pragma once
#include "engine.h"
namespace dr {
struct Output {
    int seconds=60, fps=30, edge=0;
    Style style;
    QString music;
};
void encode(Work,const QString&,const Output&,Progress,std::atomic_bool&);
}
