#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <zephyr/kernel.h>
#include <zephyr/cache.h>
#include <nrfx.h>
#include <nrf_sqspi.h>
#include <nrf_sp_qspi.h>
#include <softperipheral_regif.h>

#include <hal/nrf_gpio.h>

#include <zephyr/logging/log.h>
#include <zephyr/logging/log_ctrl.h>

LOG_MODULE_REGISTER(app, 3); //CONFIG_SQSPI_SAMPLE_LOG_LEVEL);

static nrf_sqspi_t m_qspi = {.p_reg = NRF_SP_QSPI, .drv_inst_idx = 0}; 
 
static nrf_sqspi_cfg_t m_qspi_config = { 
    .pins = 
        { 
            .sck = NRF_PIN_PORT_TO_PIN_NUMBER (1, 2), 
            .strobe = NRF_SQSPI_PINS_UNUSED, 
            .io = 
                { 
                    NRF_PIN_PORT_TO_PIN_NUMBER(2, 2), 
                    NRF_PIN_PORT_TO_PIN_NUMBER(4, 2), 
                    NRF_PIN_PORT_TO_PIN_NUMBER(3, 2), 
                    NRF_PIN_PORT_TO_PIN_NUMBER(0, 2),
                },
        },
    .skip_gpio_cfg = false,
    .skip_pmux_cfg = false,
};

static nrf_sqspi_data_fmt_t m_data_fmt = {.cmd_bit_order = NRF_SQSPI_DATA_FMT_BIT_ORDER_MSB_FIRST,
                                         .addr_bit_order = NRF_SQSPI_DATA_FMT_BIT_ORDER_MSB_FIRST,
                                         .data_bit_order = NRF_SQSPI_DATA_FMT_BIT_ORDER_MSB_FIRST,
                                         .data_bit_reorder_unit = 8,
                                         .data_swap_unit = 8,
                                         .data_container = 8,
                                         .data_padding = NRF_SQSPI_DATA_FMT_PAD_RAW};

static volatile bool m_events_dma_done = false;
static volatile bool m_events_dma_aborted = false;
static volatile bool m_events_dma_started = false;

void done_callback(const nrf_sqspi_t* p_qspi, nrf_sqspi_evt_t* p_event, void* p_context) {
    (void)p_qspi;
    (void)p_context;
    if (p_event->type == NRF_SQSPI_EVT_XFER_DONE) {
        if (p_event->data.xfer_done == NRF_SQSPI_RESULT_OK) {
            m_events_dma_done = true;
        } else if (p_event->data.xfer_done == NRF_SQSPI_RESULT_ABORTED) {
            m_events_dma_aborted = true;
        } else {
            // unknown event
        }
    } else if (p_event->type == NRF_SQSPI_EVT_XFER_STARTED) {
        if (p_event->data.xfer_done == NRF_SQSPI_RESULT_OK) {
            m_events_dma_started = true;
        }
    }
}

void configure_lane(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz, nrf_sqspi_spi_lines_t mspi_lines) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-braces"

    nrf_sqspi_dev_cfg_t qspi_dev_config = {.csn_pin = NRF_PIN_PORT_TO_PIN_NUMBER (5, 2),
                                            .sck_freq_khz = sck_freq_khz,
                                            .protocol = NRF_SQSPI_PROTO_SPI_C,
                                            .sample_sync = NRF_SQSPI_SAMPLE_SYNC_DELAY,
                                            .sample_delay_cyc = 1,
                                            // Protocol specific (MSPI)
                                            {{.spi_cpolpha = NRF_SQSPI_SPI_CPOLPHA_0,
                                              .mspi_lines = mspi_lines,
                                              .mspi_ddr = NRF_SQSPI_SPI_DDR_SINGLE,
                                              .spi_clk_stretch = false,
                                              .xip_cfg = NRF_SQSPI_SPI_XIP_MODE_DISABLED}}};

#pragma GCC diagnostic pop

    static uint16_t context = 0x45b1;
    if (nrf_sqspi_dev_cfg(p_qspi, &qspi_dev_config, done_callback, &context) != NRFX_SUCCESS) {
	    LOG_ERR("sQSPI configure lane dev_cfg failed.");
    }

    if (sck_freq_khz > 32000) {
        // Override drive strength, as it is non-standard to E0E1.
        nrf_gpio_cfg(m_qspi_config.pins.sck, NRF_GPIO_PIN_DIR_OUTPUT, NRF_GPIO_PIN_INPUT_DISCONNECT,
                     NRF_GPIO_PIN_NOPULL, NRF_GPIO_PIN_E0E1, NRF_GPIO_PIN_NOSENSE);
        nrf_gpio_cfg(m_qspi_config.pins.io[0], NRF_GPIO_PIN_DIR_OUTPUT, NRF_GPIO_PIN_INPUT_DISCONNECT,
                     NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_E0E1, NRF_GPIO_PIN_NOSENSE);
        nrf_gpio_cfg(m_qspi_config.pins.io[1], NRF_GPIO_PIN_DIR_OUTPUT, NRF_GPIO_PIN_INPUT_DISCONNECT,
                     NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_E0E1, NRF_GPIO_PIN_NOSENSE);
        nrf_gpio_cfg(m_qspi_config.pins.io[2], NRF_GPIO_PIN_DIR_OUTPUT, NRF_GPIO_PIN_INPUT_DISCONNECT,
                     NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_E0E1, NRF_GPIO_PIN_NOSENSE);
        nrf_gpio_cfg(m_qspi_config.pins.io[3], NRF_GPIO_PIN_DIR_OUTPUT, NRF_GPIO_PIN_INPUT_DISCONNECT,
                     NRF_GPIO_PIN_PULLUP, NRF_GPIO_PIN_E0E1, NRF_GPIO_PIN_NOSENSE);
        nrf_gpio_cfg(qspi_dev_config.csn_pin, NRF_GPIO_PIN_DIR_OUTPUT, NRF_GPIO_PIN_INPUT_DISCONNECT,
                     NRF_GPIO_PIN_NOPULL, NRF_GPIO_PIN_E0E1, NRF_GPIO_PIN_NOSENSE);

        // Set Fastpad bias.
        volatile unsigned * gpiohs_bias = (unsigned *)(0x50050430);
        *gpiohs_bias = 0x3;
    }
}

void configure_single(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz) {
    configure_lane(p_qspi, sck_freq_khz, NRF_SQSPI_SPI_LINES_SINGLE);
}

void configure_dual_2_2_2(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz) {
    configure_lane(p_qspi, sck_freq_khz, NRF_SQSPI_SPI_LINES_DUAL_2_2_2);
}

void configure_dual_1_1_2(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz) {
    configure_lane(p_qspi, sck_freq_khz, NRF_SQSPI_SPI_LINES_DUAL_1_1_2);
}

void configure_dual_1_2_2(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz) {
    configure_lane(p_qspi, sck_freq_khz, NRF_SQSPI_SPI_LINES_DUAL_1_2_2);
}

void configure_quad_4_4_4(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz) {
    configure_lane(p_qspi, sck_freq_khz, NRF_SQSPI_SPI_LINES_QUAD_4_4_4);
}

void configure_quad_1_1_4(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz) {
    configure_lane(p_qspi, sck_freq_khz, NRF_SQSPI_SPI_LINES_QUAD_1_1_4);
}

void configure_quad_1_4_4(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz) {
    configure_lane(p_qspi, sck_freq_khz, NRF_SQSPI_SPI_LINES_QUAD_1_4_4);
}

void configure_octal_8_8_8(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz) {
    configure_lane(p_qspi, sck_freq_khz, NRF_SQSPI_SPI_LINES_OCTAL_8_8_8);
}

void configure_octal_1_1_8(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz) {
    configure_lane(p_qspi, sck_freq_khz, NRF_SQSPI_SPI_LINES_OCTAL_1_1_8);
}

void configure_octal_1_8_8(nrf_sqspi_t* p_qspi, uint32_t sck_freq_khz) {
    configure_lane(p_qspi, sck_freq_khz, NRF_SQSPI_SPI_LINES_OCTAL_1_8_8);
}

#define NUM_OF_XFERS (1)
static void send_cmd8(nrf_sqspi_t* p_qspi, uint8_t cmd) {
    nrf_sqspi_xfer_t cmd_xfer[NUM_OF_XFERS] = {{.cmd = cmd,
                                                 .address = 0x00,
                                                 .p_data = 0x0,
                                                 .data_length = 0,
                                                 .cmd_length = 8,
                                                 .addr_length = 0,
                                                 .dummy_length = 0,
                                                 .dir = NRF_SQSPI_XFER_DIR_TX}};

    if (nrf_sqspi_xfer(p_qspi, &cmd_xfer[0], NUM_OF_XFERS, 0) != NRFX_SUCCESS) {
	    LOG_ERR("sQSPI send_cmd8 xfer failed.");
    }

    while (m_events_dma_done == false) {};
    m_events_dma_done = false;
}

static void sector_erase(nrf_sqspi_t* p_qspi, uint64_t addr) {
    nrf_sqspi_xfer_t erase[NUM_OF_XFERS] = {{.cmd = 0x20,
                                              .address = addr,
                                              .p_data = 0x0,
                                              .data_length = 0,
                                              .cmd_length = 8,
                                              .addr_length = 24,
                                              .dummy_length = 0,
                                              .dir = NRF_SQSPI_XFER_DIR_TX}};
    if (nrf_sqspi_xfer(p_qspi, &erase[0], NUM_OF_XFERS, 0) != NRFX_SUCCESS) {
	    LOG_ERR("sQSPI sector_erase xfer failed.");
    }

    while (m_events_dma_done == false) {};
    m_events_dma_done = false;
}

static void wait_not_WIP(nrf_sqspi_t* p_qspi) {
    uint8_t status = 0;
    do {
        nrf_sqspi_xfer_t read_status[NUM_OF_XFERS] = {{.cmd = 0x05,
                                                        .address = 0x0,
                                                        .p_data = &status,
                                                        .data_length = 1,
                                                        .cmd_length = 8,
                                                        .addr_length = 0,
                                                        .dummy_length = 0,
                                                        .dir = NRF_SQSPI_XFER_DIR_RX}};
        if (nrf_sqspi_xfer(p_qspi, &read_status[0], NUM_OF_XFERS, 0) != NRFX_SUCCESS) {
		LOG_ERR("sQSPI wait not WIP xfer failed.");
	}

        while (m_events_dma_done == false) {};
        m_events_dma_done = false;
    } while (status & 0x01);
}

static void flash_write_enable(nrf_sqspi_t* p_qspi) {
    send_cmd8(p_qspi, 0x06);

    wait_not_WIP(p_qspi);
}

static void flash_high_perf(nrf_sqspi_t* p_qspi) {
    uint32_t data[1] = {0x020042};
    nrf_sqspi_xfer_t high_perf[NUM_OF_XFERS] = {{.cmd = 0x01,
                                                  .address = 0x0,
                                                  .p_data = data,
                                                  .data_length = 3,
                                                  .cmd_length = 8,
                                                  .addr_length = 0,
                                                  .dummy_length = 0,
                                                  .dir = NRF_SQSPI_XFER_DIR_TX}};
    nrf_sqspi_xfer(p_qspi, &high_perf[0], NUM_OF_XFERS, 0);

    while (m_events_dma_done == false) {};
    m_events_dma_done = false;
}

static void flash_write(uint64_t addr, uint8_t* p_data, uint32_t data_len, uint32_t cmd) {
    nrf_sqspi_xfer_t write_data[NUM_OF_XFERS] = {{.cmd = cmd,
                                                   .address = addr,
                                                   .p_data = p_data,
                                                   .data_length = data_len,
                                                   .cmd_length = 8,
                                                   .addr_length = 24,
                                                   .dummy_length = 0,
                                                   .dir = NRF_SQSPI_XFER_DIR_TX}};
    if (nrf_sqspi_xfer(&m_qspi, &write_data[0], NUM_OF_XFERS, 0) != NRFX_SUCCESS) {
	    LOG_ERR("sQSPI flash write xfer failed.");
    }

    while (m_events_dma_done == false) {};
    m_events_dma_done = false;
}

static void flash_read(uint64_t addr, uint8_t* p_data, uint32_t data_len, uint32_t cmd, uint8_t dummy_length) {
    nrf_sqspi_xfer_t read_data[NUM_OF_XFERS] = {{.cmd = cmd,
        .address = addr,
        .p_data = p_data,
                                                  .data_length = data_len,
                                                  .cmd_length = 8,
                                                  .addr_length = 24,
                                                  .dummy_length = dummy_length,
                                                  .dir = NRF_SQSPI_XFER_DIR_RX}};
    if (nrf_sqspi_xfer(&m_qspi, &read_data[0], NUM_OF_XFERS, 0) != NRFX_SUCCESS) {
	    LOG_ERR("sQSPI flash read xfer failed.");
    }

    while (m_events_dma_done == false) {};
    m_events_dma_done = false;
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

static void flash_write_quad(uint64_t addr, uint8_t* p_data, uint32_t data_len) {
    flash_write(addr, p_data, data_len, 0x38);
}

static void flash_write_single(uint64_t addr, uint8_t* p_data, uint32_t data_len) {
    flash_write(addr, p_data, data_len, 0x02);
}

static void flash_read_1_1_1(uint64_t addr, uint8_t* p_data, uint32_t data_len) {
    flash_read(addr, p_data, data_len, 0x03, 0);
}

static void flash_read_fast_1_1_1(uint64_t addr, uint8_t* p_data, uint32_t data_len) {
    flash_read(addr, p_data, data_len, 0x0B, 8);
}

static void flash_read_1_2_2(uint64_t addr, uint8_t* p_data, uint32_t data_len) {
    flash_read(addr, p_data, data_len, 0xBB, 4);
}

static void flash_read_1_1_2(uint64_t addr, uint8_t* p_data, uint32_t data_len) {
    flash_read(addr, p_data, data_len, 0x3B, 8);
}

static void flash_read_1_4_4(uint64_t addr, uint8_t* p_data, uint32_t data_len) {
    flash_read(addr, p_data, data_len, 0xEB, 6);
}

static void flash_read_1_1_4(uint64_t addr, uint8_t* p_data, uint32_t data_len) {
    flash_read(addr, p_data, data_len, 0x6B, 8);
}

#pragma GCC diagnostic pop



/*********************************************************************************/

void flpr_isr_installer(void)
{
	IRQ_CONNECT(SP_VPR_IRQn, 2, nrf_sqspi_irq_handler, 0, 0);
	irq_enable(SP_VPR_IRQn);
}

int main(void)
{
	// NOTE: Set Oscillators to 128MHz
	NRF_OSCILLATORS->PLL.FREQ = OSCILLATORS_PLL_FREQ_FREQ_CK128M;
	// NOTE: Setting VPR to secure
	NRF_SPU00_S->PERIPH[0xC].PERM =
		(SPU_PERIPH_PERM_SECATTR_Secure << SPU_PERIPH_PERM_SECATTR_Pos);

        m_events_dma_aborted = false;
        m_events_dma_done = false;
        m_events_dma_started = false;

        LOG_INF("> sQSPI Sample");
	flpr_isr_installer();

	if (nrf_sqspi_init(&m_qspi, &m_qspi_config) != NRFX_SUCCESS) {
		LOG_ERR("sQSPI init failed.");
	}
	LOG_INF("> Initialized");
        
        if (nrf_sqspi_init_check(&m_qspi) == false) {
		LOG_ERR("sQSPI not initialized.");
	}
	LOG_INF("> Initialized");

    	if (nrf_sqspi_activate(&m_qspi) != NRFX_SUCCESS) {
		LOG_ERR("sQSPI could not activate.");
	}
        LOG_INF("> Activation done");

	if (nrf_sqspi_dev_data_fmt_set(&m_qspi, &m_data_fmt) != NRFX_SUCCESS) {
		LOG_ERR("sQSPI could not set data format.");
	}
        LOG_INF("> Setup done");

    configure_single(&m_qspi, 5818);
    LOG_INF("> Single lane configured");
    flash_write_enable(&m_qspi);
    LOG_INF("FLASH write enable");
    flash_high_perf(&m_qspi);
    LOG_INF("FLASH high perf mode");
    wait_not_WIP(&m_qspi);
    LOG_INF("> Read status ...");

    uint8_t status[2] = {0,0};
    nrf_sqspi_xfer_t read_status[NUM_OF_XFERS] = {{.cmd = 0x15,
                                                    .address = 0x0,
                                                    .p_data = &status,
                                                    .data_length = 2,
                                                    .cmd_length = 8,
                                                    .addr_length = 0,
                                                    .dummy_length = 0,
                                                    .dir = NRF_SQSPI_XFER_DIR_RX}};
    if (nrf_sqspi_xfer(&m_qspi, &read_status[0], NUM_OF_XFERS, 0) != NRFX_SUCCESS) {
	    LOG_ERR("sQSPI xfer failed.");
    }
    LOG_INF("> Read status xfer");

    while (m_events_dma_done == false) {}
    m_events_dma_done = false;
    LOG_INF("> Read status done!");

    if (status[1] != 0x2) {
	    LOG_ERR("FLASH high performance mode failed.");
    }
    LOG_INF("FLASH high performance mode");

    uint32_t data_w[5] = {0x21436587, 0x78563412, 0x01EFCDAB, 0x98BADCFE, 0xADDE};
    uint32_t data_r[5] = {0x0, 0x0, 0x0, 0x0, 0x0};

    
    configure_single(&m_qspi, 8000);
    flash_write_enable(&m_qspi);
    sector_erase(&m_qspi, 0x740000);
    wait_not_WIP(&m_qspi);

    flash_write_enable(&m_qspi);
    configure_quad_1_4_4(&m_qspi, 32000);
    flash_write_quad(0x740000, (uint8_t*)data_w, 18);

    configure_single(&m_qspi, 8000);
    wait_not_WIP(&m_qspi);

    configure_quad_1_4_4(&m_qspi, 32000);
    flash_read_1_4_4(0x740000, (uint8_t*)data_r, 18);
    for (int i = 0; i < 5; i++) {
        if (data_w[i] != data_r[i]) {
		LOG_ERR("Flash data_w[%x] != data_r[%x]", data_w[i], data_r[i]);
	} else {
		LOG_INF("Flash data_w[%x] == data_r[%x]", data_w[i], data_r[i]);
        }
    }
    LOG_INF("> Write and Read to flash DONE.");
    nrf_sqspi_deactivate(&m_qspi);
    LOG_INF("sQSPI deactivated.");

	while (true) {
		while (LOG_PROCESS()) {
		}

                k_busy_wait(500 * USEC_PER_MSEC);
		/* Wait for an event. */
		__WFE();

		/* Clear Event Register */
		__SEV();
		__WFE();
	}

	return 0;
}

#if defined(NOSTDLIB)
void _start(void)
{
	main();

	while (true) {
	}
}
#endif
