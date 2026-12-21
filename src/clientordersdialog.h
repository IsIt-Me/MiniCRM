#pragma once

#include "client.h"

class QWidget;

// The caller's order list is replaced only after explicit acceptance and a change.
bool editClientOrders(QWidget *parent, const QString &clientName, QList<Order> &orders);