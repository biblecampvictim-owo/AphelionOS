It is recommended you emulate/virtualize AphelionOS on your host OS as it has not been tested on
real hardware, Even though we are getting close to running AphelionOS on actual hardware.

Therefore:
*********************************************************
How to run AphelionOS on Linux - based Operating Systems:
*********************************************************

Install qemu first. for instructions on how to do that, check out:
https://www.qemu.org/download/ once you have that
Download from the latest release tag and unzip.
Open your terminal and CD into your downloaded unzipped AphelionOS folder. Run "run.sh" via the terminal (./run.sh). type 1 and hit enter.
What you should expect:
Expect everything to function properly.

******************************************
How to run AphelionOS On Windows / MacOS:
******************************************

step 1: Have VirtualBox installed. You can also use VMware or any other hypervisor, but this tutorial is fit for VirtualBox.

step 2: make sure you are in expert mode.

step 3: Download the windows/MacOS .zip file from the latest release tag.
Unzip it, You will find 2 files: an .iso and an .vdi

step 4: make your machine. Name it "AphelionOS" (any other name can also be done)

step 5: In the ISO Image bar, choose the "aphelionos.iso" from your unzipped folder.

step 6: Make sure the OS is set to "Other" and the OS Version is set to "Other/Unknown (64 bit)" (MAKE SURE IT SPECIFIES 64 BIT!!)

It should look like this (the directory path can be different for your computer, that doesn't matter as long as you have the aphelionos.iso :

<img width="1087" height="769" alt="Screenshot_20261220_131042" src="https://github.com/user-attachments/assets/e9f1bf11-4e93-4d75-9748-1f5026574a73" />

step 7: Now before you hit "finish", make sure you go to "specify virtual hard disk" and click on: "Create Virtual Machine without a Virtual Hard Disk" (we will add it later)

step 8: Hit "Finish" but before you boot AphelionOS go to "Settings" (the gear icon).

step 9: Go to "system" and on the "Motherboard" tab make sure "Optical" is at the top.

<img width="1213" height="742" alt="image" src="https://github.com/user-attachments/assets/2fa63266-7567-42c2-8030-1c7cebdc5eb0" />

step 10: Go from the "Motherboard" tab to the "Acceleration" tab and make sure to uncheck nested paging.

step 11: now leave the system category and go to the "storage" category. You will likely see this (If not, Don't worry. just follow along.):
<img width="1213" height="742" alt="image" src="https://github.com/user-attachments/assets/42bb054b-0aa2-47de-81a9-7bc0e25c6497" />

step 12: You are going to want to hover over the "Controller: IDE" bar and click on the blue hard drive with an plus icon (THE HARD DRIVE ONE. NOT THE CD/DONUT SHAPED ONE!!!).

step 13: Click on the "Add" icon and add the .vdi from your unzipped folder. Then click "Choose" on the bottom right to add it.
You should now have this:
<img width="1217" height="738" alt="image" src="https://github.com/user-attachments/assets/c756a46a-6c37-4e90-83ce-215e8f6d22a7" />

step 14: Click on the aphelionos.iso and make sure its set to: "IDE Secondary Device 0" on the right

step 15: Click on the "fat32_1.5.1.vdi" and make sure its set to: "IDE Primary Device 0" on the right

So you should have this:
fat32_1.5.1.vdi: "IDE Primary Device 0" and for
aphelionos.iso: IDE Secondary Device 0
<img width="1217" height="738" alt="image" src="https://github.com/user-attachments/assets/e11a47ee-39b8-460b-b887-4b84ac73c443" />

step 16: Double check everything to make sure you have everything right (PLEASE dont skip this. If you do one thing wrong you will probably have to delete the VM, Possibly re download and do it all over again).

step 17: Now hit "ok" to save all your changes.

step 18: Now boot it. If you did everything right, You should now be welcomed! make sure it says "FAT32 mounted" on the top left.

<img width="1217" height="738" alt="image" src="https://github.com/user-attachments/assets/e28c4b86-b13a-4379-b24f-f63d36a9346a" />

*******************************************
Instructions for if something doesn't work:
*******************************************

If none of your issues are covered here below, post it as an issue in the issues tab.

If audio does not work right off the bat, make sure the Audio Controller is at ICH AH97, and try selecting different Host Audio Drivers until you find the one
that fits your own operating system.
<img width="602" height="324" alt="image" src="https://github.com/user-attachments/assets/71e3a27e-34d5-4f63-aa9e-b5d370a447a3" />



Make sure to check virtualbox logs in case of audio issues! (Or any issue in general). It can reveal more than you think!



<img width="710" height="645" alt="image" src="https://github.com/user-attachments/assets/a597f8ae-6a57-48f3-8749-565de10281e7" />

In this example i had set the Host Audio Driver to "default". VirtualBox failed to recognize it. After I changed the host audio driver to PulseAudio, It worked for me! It can be different for everyone, so make sure to try all of them.

<img width="1113" height="109" alt="image" src="https://github.com/user-attachments/assets/8614ec8c-6efb-40c8-84fb-5734e802296f" />


If it says something along the lines of "ATA Device not found" You (probably) accidentally did step 14 / step 15 wrong. You will have to retry.

If it says "guru meditation" you (probably) forgot to set OS version to Other/Unknown (64 bit).

Oh and you can expand the window a bit if you are struggling to see the edges.

BTW, the machine view can be pretty small. Just increase the size here in case you didn't know.
<img width="1966" height="1294" alt="image" src="https://github.com/user-attachments/assets/526fce49-7aa2-4b9e-9e2b-ae21fdf53ed3" />

Happy exploring! I really appreciate you for checking this out!
