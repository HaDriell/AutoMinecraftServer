# What is Auto Minecraft Server ?

I have marvelous kids that love to play Minecraft. Sadly the Bedrock edition imposes updates on Mobile devices, so very often I had someone holding my sleeves asking why they couldn't log into our LAN server. After multiple iterations on solving that issue for good, I resorted to making a Windows Service that would manage Updates & Running the LAN server automagically for me.

# Feedback & Take aways

This was a very fun & interesting week-long project. I like being close to the OS although I'd also love diving into abstraction layer development. Maybe a future update will bring a Linux port ?

- This was a first dive into C++ Windows Service programming for me. I have used mostly the MSDN documentation pages to learn about the API & OS features.
- I did a little bit of reverse engineering to understand how Minecraft's API allows checking for updates. Scrapping the Web Page was not the solution.
- I learnt more about CMake installation on Windows specifically for my dependencies (lipzip & WolfSSL)
