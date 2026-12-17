#pragma once

#include <QtGlobal>

class OrderChartWidget;
class QWidget;

// The port can be overridden by tests. Requests always stay on IPv4 loopback.
QWidget *createChartExplanationWidget(OrderChartWidget *chart, QWidget *parent = nullptr,
                                      quint16 port = 11434);
