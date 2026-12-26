# Observer

The observer board captures the output of the driver under test. From its capture come the entries of `wire` in the record of a round ([record.md](record.md)): one entry for each data unit on the line. This document states, for each kind of peripheral, where its line is, how the bench sets the peripheral up, what a data unit on the line is, and what a request looks like.

## Lines

| Channel | Line | Pin of the target | Pin of the observer |
|---|---|---|---|
| 1 | Output of the driver | PB10 | PC6 |
| 2 | Marker ([alignment.md](alignment.md)) | PB12 | PC7 |
| 3 | Second line of the driver | PB15 | PC8 |
| 4 | Output of the driver | PB9 | PC9 |

The observer stores the time of every edge of a captured line. A bit time is one period of the clock of the peripheral, whose rate is the speed of the round.

## Serial line

| | |
|---|---|
| Line | The transmit line of USART3, channel 1 |
| Data unit | One frame: a start bit, the data bits with the lowest first, the parity bit if there is one, and the stop bits. It begins with the start bit and ends with the stop bits |
| A request of n data units | n frames |

The bench sets the peripheral up in one of three forms:

| Form | Line | Set-up | Frame |
|---|---|---|---|
| UART | Rests high. The start bit is low, the stop bit high | 8 data bits, no parity, 1 stop bit | 10 bit times |
| Infrared | Rests low. A bit that is 0 is a pulse of 3/16 of a bit time, a bit that is 1 shows nothing | 8 data bits, no parity, 1 stop bit | 10 bit times |
| Smart card | Rests high. The start bit is low, the stop bits high | 8 data bits, even parity, 1.5 stop bits | 11.5 bit times |

## SPI

| | |
|---|---|
| Lines | The clock of SPI2, channel 1, and its data from the master, channel 3 |
| Set-up | Master. The clock rests low and gives one pulse for each bit; the data is valid at the rising edge of the pulse. 8 bits, the highest first |
| Data unit | The 8 pulses of a byte. It begins with the rising edge of its first pulse and ends with the falling edge of its last pulse |
| A request of n data units | n times 8 pulses |

## CAN

| | |
|---|---|
| Line | The transmit line of CAN1, channel 4. It rests high |
| Set-up | Loopback. Data frames with an identifier of 11 bits |
| Data unit | One data byte of a frame. The data units of a frame cover all of it: the first begins with the start of the frame, the last ends with the end of the frame |
| A request of n data units | One frame with n data bytes. Besides them the frame has 44 bit times and its stuffed bits |

## Timer

| | |
|---|---|
| Line | The output of channel 3 of TIM2, channel 1. It rests low |
| Set-up | TIM2 counts at the speed of the round. The line shows the counter in one of the two forms below |
| Data unit | One bit time in which the line is high |
| A request of n data units | The line is high for n bit times |

| Form | The driver | The line is high |
|---|---|---|
| Counter | Starts the counter at 0 for each request and stops it at the end of the request | While the counter is not 0 |
| Alarm | Lets the counter run all the time and sets a compare value for each request | While the counter is below the compare value. After a cancel that the driver has accepted, the adapter sets the compare value to the counter, and the line falls |

## DMA

| | |
|---|---|
| Line | PB10 as an output pin, channel 1. It rests low |
| Set-up | A transfer from memory to the register that sets and clears the pins of the port, in words of 32 bits |
| Data unit | A fixed number of words: the first sets the line, the one in the middle clears it, the others change nothing. It begins with the rising edge and ends with its last word |
| A request of n data units | n pulses |
