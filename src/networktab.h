#pragma once

#include <QWidget>

class QStatusBar;
class UdpChat;

QWidget *createNetworkTab(QStatusBar *status, QWidget *parent, UdpChat *transport = nullptr);
