# Multi-core support (e.g. TL322X: D25 + N22): the API headers in include/ - the mailbox message
# queues (tlk_mailbox.h, each multi-core MCU package has its driver), starting a core
# (tlk_multicore.h), the remote calls (tlk_remote.h) and raw data (tlk_remote_data.h). A driver's
# server and its slave core calls are in the driver itself (e.g. packages/TL322X/drivers/tlk_gpio.c).

add_sources_ifdef(CONFIG_TLK_REMOTE "src/tlk_remote.c")
add_sources_ifdef(CONFIG_TLK_REMOTE_DATA "src/tlk_remote_data.c")
add_sources_ifdef(CONFIG_TLK_REMOTE_WAKEUP "src/tlk_remote_wakeup.c")
