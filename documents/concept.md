## Lilygo T-Display Lora Test

I would like to make a small test app which can be run on two LilyGO T-Display S3 Pro LR1121 to test the ability of different Lora power and spread factors to communicate in narrow cave passage ways. This is not a final application but an application to test the communication pathway in a real environment and better understand how what settings will be needed in the final multi-hop/node application.

I would like to use the OLED display for clear output and touch screen to start and stop transmittion.

Practically I will be using the app to test both the minimum power i can use and also establish the maximum distance underground I can actually achive.

One unit will sit at the cave entrance "entrance" unit and transmit continiously and the other "mobile" unit I will walk into the cave with as the I would like to be able to test and confirm readings from the "mobile" unit as the entrance unit will run unattended.

The UI on the T-display screen should be clean and clear with good size text that is easy to read.

I would like to use LoraMesher library for testing.

I would like some adaptive power and SF factor logic where the "entrance" and "mobile" node are able at each test site to establish the lowest power possible to achieve a two way link.

It would be useful if we used haptic feedback to buzz when I am walking in and the signal is lost.

