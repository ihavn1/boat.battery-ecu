#include "ecu_onewire_temperature.h"
#include "onewire_helper.h"

void add_onewire_temp(sensesp::onewire::DallasTemperatureSensors* dts,
                      unsigned int read_delay, const char* base_name,
                      const char* signal_k_path, const char* human_label,
                      int sensor_sort, int linear_sort, int sk_sort) {
  ecu_common::addOneWireTemperature(dts, read_delay, base_name, signal_k_path,
                                    human_label, sensor_sort, linear_sort,
                                    sk_sort);
}
