#pragma once

class ApiClient;
class OrderChartWidget;
class QWidget;

// An injected ApiClient lets tests work with a temporary cache and no Internet.
QWidget *createExchangeRatesWidget(OrderChartWidget *chart, QWidget *parent = nullptr,
                                   ApiClient *api = nullptr);
