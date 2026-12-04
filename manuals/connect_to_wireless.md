# OpenTrickler Wireless

The OpenTrickler joins your Wi-Fi so that you can use it from a phone, a tablet or a computer, and so that it can find firmware updates. It joins 2.4 GHz networks only: the Pico's radio has no 5 GHz.

A new unit, or one after a factory reset, starts as its own Wi-Fi hotspot, named `opentrickler-` and four characters made from its Pico's unique id. Its password is `opentrickler`, the same on every unit. The set-up runs on your phone's browser, and the unit's screen, if it has one, follows each step.

Anyone near the unit who knows the password can join its hotspot and use the unit, so finish the set-up onto your own Wi-Fi rather than keep the unit on its hotspot.

## The green LED

The Pico's own green LED shows the Wi-Fi, which helps on a unit with no screen:
- **Solid:** joined to your Wi-Fi.
- **Slow flashing** (one second on, one second off): the unit is its own hotspot, waiting for you to connect it.
- **Fast flickering:** starting up, or joining.

## With a phone

1. On the unit's main menu, choose **Set up this unit**. The unit shows a code.

   ![Set up this unit, on the main menu](../resources/connect_to_wireless/setup_unit_offer.png)
   ![The code to scan](../resources/connect_to_wireless/setup_unit_code.png)

2. Scan the code with your phone's camera and join the network it offers. The set-up page opens by itself. If it does not, open `http://192.168.4.1` in the phone's browser.
3. **Choose your Wi-Fi** from the list, strongest first. A network that is not listed may be 5 GHz only; **Another network** lets you type a hidden network's name.

   <img src="../resources/connect_to_wireless/setup_choose_network.png" alt="Choose your Wi-Fi network" width="300">

4. **Type its password** and press **Join**. The phone and the unit's screen both count the seconds while it joins (up to 30).

   <img src="../resources/connect_to_wireless/setup_password.png" alt="The password" width="300">

5. Once it has joined, the page shows the address the unit will have on your Wi-Fi. Press **Next**.

   <img src="../resources/connect_to_wireless/setup_joined.png" alt="Joined" width="300">

6. **The scale:** choose its make. Its weight shows live, so you can see that the scale talks to the unit. **The motors:** the page shows whether each driver was found. You can skip either step and come back to it in **Settings**. **The servo gate**, a step of its own after the motors: say whether one is **Fitted**, then **Set up** its shutters' ends and speeds by watching it move, or **Check plugs**; both can be done later, in **Settings**.

   <img src="../resources/connect_to_wireless/setup_scale.png" alt="The scale" width="300">

7. **Finish.** The unit leaves its hotspot and stays on your Wi-Fi, and your phone goes back to your own network. The unit's screen shows where to find it: `http://opentrickler-XXXX.local`, or its IP address.

   <img src="../resources/connect_to_wireless/setup_ready.png" alt="Ready" width="300">
   ![Done, on the unit's screen](../resources/connect_to_wireless/setup_unit_done.png)

If you choose **Skip: keep the unit's own hotspot**, the unit stays its own hotspot. Its page is then at `http://192.168.4.1` from a phone or computer joined to that hotspot.

## With a computer, or without the code

Join the unit's hotspot, `opentrickler-XXXX`, from any computer, tablet or phone, with the password `opentrickler`, then open `http://192.168.4.1`. The same set-up opens. The unit's **Wi-Fi** page shows the hotspot's name and password too.

![The Wi-Fi page on the unit's own hotspot](../resources/connect_to_wireless/setup_unit_hotspot.png)

## Without a screen

The screen is optional. A unit without one is set up the same way, from a phone or a computer:

1. Power the unit. The Pico's green LED flashes slowly once it is its own hotspot.
2. In your phone's or computer's Wi-Fi list, find the network named `opentrickler-` and four characters, and join it with the password `opentrickler`.
3. The set-up page opens by itself. If it does not, open `http://192.168.4.1`. Then follow steps 3 to 7 above.

Note the address the set-up page shows once the unit has joined (step 5): a unit without a screen cannot show it later. Once the unit is on your Wi-Fi, its green LED is solid.

## Afterwards

- **Find the unit:** its **Wi-Fi** page shows its name (`opentrickler-XXXX.local`) and its IP address. Open either in a browser on the same network.
- **If your Wi-Fi is away,** the unit tries it again every minute. It does not forget it.
- **Another network:** change it in the web page's **Settings › Wi-Fi**. A factory reset (**Settings › Factory reset** on the unit, or the web page's **Unit** page) clears every setting and starts the set-up again.
