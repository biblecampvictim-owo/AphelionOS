Hello and thanks for checking out AphelionOS v1.5.2!

To run AphelionOS, check out HOWTORUN.md

Heres the 1.5.2 additions:
- Working audio for VirtualBox. For instructions on how to make that work, check out HOWTORUN.md
   
Heres the 1.5.1 additions:
- Windows and MacOS virtualization support for 1.5

Here's the new 1.5 additions:
-  Option to choose what theme you want on boot

-  An entire filesystem, with the following commands:
                  write <filename> <text>
                  read <filename>
                  cd <directory>
                  mkdir <directory>
                  rm <filename>
                  rmdir <directory>
                  ls
                  pwd
- An fully customizable topbar, It shows the current time and date,  the OS name, and TSC (Time Stamp Counter)

- An "topbar" command which allows you to configure the topbar using a special .config file it creates, Its not pre - created. You have to type in "topbar save" to create it. Then you can modify it using topbar set <key> <value>.
 This allows you to customize things such as: 
      - The time
      - The date
      - The bar color
      - The text color
      - Turn TSC off/on  (with show_cpu_insn)  [ON = 1 OFF = 0]
      - Enable/Disable the topbar
      - Change OS name
      - Show OS name

I also added an easter egg, Youll have to look into the source code to find it :-) 

For installation instructions, check out HOWTORUN.MD
For Downloading it, Download from the latest release tag


<img width="966" height="539" alt="Screenshot_20261219_153110" src="https://github.com/user-attachments/assets/126743d6-3afb-4a5f-a57f-e2d59f38e10c" />
