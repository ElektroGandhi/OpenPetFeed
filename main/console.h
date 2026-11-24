// Setup over the USB cable (for when the setup Wi-Fi cannot be used).
// Lines on the USB serial port, fields separated by TAB:
//   wifi<TAB>ssid<TAB>password   store home Wi-Fi and restart (password is never echoed)
//   cat<TAB>name                 set the cat's name
//   status                       print Wi-Fi state
#pragma once

void console_start(void);
