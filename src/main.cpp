#include "imu_spi_dma.hpp"
#include "stm32f4xx.h"

int main() {
    auto& imu_driver = imu::Spi1DmaDriver::instance();

    // Initialize SPI1 + DMA2 Stream0/3 + EXTI0 (DRDY) for 15-byte burst IMU reads
    imu_driver.init(0x3BU);

    imu::ImuRawSample sample{};
    volatile int32_t filtered_gyro_z = 0;

    while (true) {
        __disable_irq();
        const bool have_sample = imu_driver.tryReadLatest(sample);
        if (!have_sample) {
            // A pending IRQ wakes WFI and runs once interrupts are unmasked.
            __DSB();
            __WFI();
        }
        __enable_irq();

        if (have_sample) {
            // Replace with your attitude estimator / sensor fusion pipeline
            filtered_gyro_z = (filtered_gyro_z * 3 + sample.gyro_z) / 4;
        }
    }
}
