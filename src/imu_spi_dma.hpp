#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace imu {

// 1 command byte + 14 payload bytes (Accel XYZ, Temp, Gyro XYZ)
inline constexpr std::size_t kBurstTransferLen = 15U;

struct ImuRawSample {
    int16_t accel_x{0};
    int16_t accel_y{0};
    int16_t accel_z{0};
    int16_t temp{0};
    int16_t gyro_x{0};
    int16_t gyro_y{0};
    int16_t gyro_z{0};
    uint32_t sequence{0};
};

class Spi1DmaDriver {
public:
    static Spi1DmaDriver& instance() noexcept;

    // Configures PA4 (CS), PA5/6/7 (SPI1), PA0 (EXTI0 DRDY), and DMA2 Stream0/Stream3
    void init(uint8_t first_reg_addr = 0x3BU) noexcept;

    // Triggered by EXTI0 DRDY interrupt to launch a 15-byte SPI1 DMA burst read
    void onDrdyInterrupt() noexcept;

    // Triggered by DMA2_Stream0 Transfer Complete interrupt
    void onDmaRxCompleteInterrupt() noexcept;
    void onDmaErrorInterrupt() noexcept;

    // Non-blocking consumer read from main loop
    bool tryReadLatest(ImuRawSample& out) noexcept;

private:
    Spi1DmaDriver() = default;

    static void csLow() noexcept;
    static void csHigh() noexcept;
    static void disableStreamsAndWait() noexcept;

    alignas(4) std::array<uint8_t, kBurstTransferLen> tx_buf_{};
    alignas(4) std::array<uint8_t, kBurstTransferLen> rx_buf_{};

    ImuRawSample latest_sample_{};
    std::atomic<bool> busy_{false};
    std::atomic<bool> has_new_sample_{false};
    uint32_t sample_counter_{0};
};

} // namespace imu
