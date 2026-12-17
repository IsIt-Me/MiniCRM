#pragma once

#include <QtGlobal>

class QWidget;

// The port can be overridden by tests. Requests always stay on IPv4 loopback.
QWidget *createHelpChat(QWidget *parent = nullptr, quint16 port = 11434);
