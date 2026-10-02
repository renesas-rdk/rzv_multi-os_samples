# RZ/V2H RDK Multi-OS Samples

e2studio sample projects for the Cortex-M33 and Cortex-R8 cores of the RZ/V2H RDK, based on the RZ Multi-OS Package (OpenAMP / RPMsg).

## Demos

| Project | Core | Description |
|---|---|---|
| `rzv2h_rdk_blinky` | CM33 | Minimal FreeRTOS demo that blinks LED0 (PB4). |
| `rzv2h_rdk_cm33_rpmsg_linux_rtos_demo` | CM33 | RPMsg communication between Linux (CA55) and FreeRTOS on CM33. |
| `rzv2h_rdk_cr8_core0_rpmsg_linux_rtos_demo` | CR8 core0 | RPMsg communication between Linux (CA55) and FreeRTOS on CR8 core0. |
| `rzv2h_rdk_cr8_core1_rpmsg_linux_rtos_demo` | CR8 core1 | RPMsg communication between Linux (CA55) and FreeRTOS on CR8 core1. |
| `rzv2h_rdk_cm33_rpmsg_rtos_rtos_demo` | CM33 | RPMsg master for RTOS-to-RTOS communication: echo test with CR8 core0 (default) or CR8 core1. |
| `rzv2h_rdk_cr8_core0_rpmsg_rtos_rtos_demo` | CR8 core0 | RPMsg slave of the CM33 demo, or master towards CR8 core1 (CR8-to-CR8 mode). |
| `rzv2h_rdk_cr8_core1_rpmsg_rtos_rtos_demo` | CR8 core1 | RPMsg slave of the CM33 demo, or slave of CR8 core0 (CR8-to-CR8 mode). |
| `rzv2h_rdk_cr8_core0_rpmsg_microros_demo` | CR8 core0 | micro-ROS node `cr8_node` over RPMsg, publishing a `std_msgs/Int32` heartbeat on `/cr8/heartbeat` at 10 Hz. |

## Tools

| Folder | Description |
|---|---|
| `release_rtt_reader` | Reads the SEGGER RTT log of CM33 / CR8 while e2studio debug sessions are attached. See its `README.md`. |

## Documentation

Setup, build and run instructions are in the online manual:
https://renesas-rdk.github.io/rzv2h_rdk_documentation/latest/chapter-3/multi_os/multi_os.html
