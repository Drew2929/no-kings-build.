# 4PlayersCoop v1.1.0 controls

[Back to the setup guide](README.md) · [Device assignments](#device-assignments) · [Vehicles](#vehicles) · [Testing](#testing) · [Fallback shortcuts](#fallback-shortcuts)

P1 is the native Story Mode protagonist. P2, P3 and P4 are co-op characters with their own controls. PlayStation labels assume the standard button layout exposed to the host.

## Mod Menu

| Action | Keyboard | Xbox | PlayStation |
| --- | --- | --- | --- |
| Open or close | F8 | RB + D-pad Left or click both sticks | R1 + D-pad Left or L3 + R3 |
| Move up or down | Up / Down arrows | D-pad or left stick | D-pad or left stick |
| Select or change a setting | Enter | A | Cross |
| Back or close at root | Backspace | B | Circle |
| Browse highlighted NPCs in the appearance picker | Left / Right arrows | D-pad Left / Right | D-pad Left / Right |

Most menu pages suspend gameplay input. The **Testing** page keeps movement live. Close the menu before trying normal gameplay controls.

## Device assignments

1. Connect controllers and launch with `Play-Coop.cmd`. In Story Mode, choose **P1 → Device**. **Automatic** can use an available controller or the keyboard.
2. Choose **P2 → Create P2**, then **P2 → Device**. Repeat for P3 and P4 as needed. Choose a specific device for predictable seating.
3. For example, give P1 a controller first, then assign the keyboard and mouse to P2. They form one input device. P1 can use the keyboard even with a controller selected until a clone takes it.
4. To free a clone's device, select **Unassigned** or choose another device. **Automatic** lets the mod pick one. Reconnect a disconnected controller or reassign its slot.

Assignments are saved in `profile/data/coop-input.cfg`. A pending creation or revivable body can reserve a device. Wait for removal to finish or select **Retry removal** when offered. If a slot says **Waiting for task**, let the original request finish. **Restart required** means that slot cannot safely retry in this session.

## P1 Native Controls

With the standard camera, use the game prompts and LARP bindings. These are common defaults for the host's keyboard and mouse layout. Custom host mappings and in-game context can change them.

| Action | Keyboard and mouse | Xbox | PlayStation |
| --- | --- | --- | --- |
| Move / look | W A S D / mouse | Left / right stick | Left / right stick |
| Sprint / jump | Shift / Space | A / X | Cross / Square |
| Aim / fire | Right / left mouse button | LT / RT | L2 / R2 |
| Weapon wheel / reload | Tab / R | LB / B | L1 / Circle |
| Cover / interact | Q / E | RB / D-pad Right | R1 / D-pad Right |
| Enter or exit vehicle | F | Y | Triangle |

## P1 Dynamic Camera Controls

Toggle **Dynamic camera** in the menu or press **Ctrl+6** when available. On foot, with a supported weapon, P1 gains co-op auto-aim. Movement stays on W A S D or the left stick. Binoculars and vehicle controls retain their native behavior.

| Action | Keyboard and mouse | Xbox | PlayStation |
| --- | --- | --- | --- |
| Hold aim / fire | Right / left mouse button | LT / RT | L2 / R2 |
| Previous / next target while aiming | Q / E | LB / RB | L1 / R1 |
| Directional switch | Q / E | Flick right stick | Flick right stick |

## P2–P4 Keyboard & Mouse

| Action | Input |
| --- | --- |
| Move | W A S D |
| Walk / sprint | Hold Left Alt / Left Shift while moving |
| Jump | Space |
| Aim / fire | Right / left mouse button, or C / G respectively |
| Previous / next target | Hold right mouse button or C, then tap Q / E |
| Cycle weapon | Tab |
| Interact with a nearby pickup | E outside aim, with pickups enabled |
| Break free during a close attack | Space or E |
| Enter or exit a vehicle | F |

## P2–P4 Controller

| Action | Xbox | PlayStation |
| --- | --- | --- |
| Move / adjust pace | Left stick | Left stick |
| Sprint while moving | A or click left stick | Cross or L3 |
| Jump | X | Square |
| Aim / fire | LT / RT | L2 / R2 |
| Switch targets while aiming | Flick right stick | Flick right stick |
| Cycle weapon | LB | L1 |
| Interact / pick up | B | Circle |
| Break free during a close attack | X or B | Square or Circle |
| Enter or exit a vehicle | Y | Triangle |

### Auto-aim and Q/E

Aim to acquire an eligible human target. The lock stays on that target while valid. With **Friendly Fire** enabled, teammates are eligible too. Animals are excluded from co-op auto-aim.

Tap **Q** for the previous target or **E** for the next. Release the key before switching again. On a controller, flick the right stick left or right and return it to center between switches. **Only P1 with Dynamic Camera** uses the shoulder buttons to switch targets. For P2–P4, LB / L1 cycles weapons even while aiming.

P2–P4 can switch on foot or as passengers with either camera. During a close attack, breaking free takes priority over switching with E. Release Ctrl before using keyboard aim or target switching.

## Vehicles

**P1** follows the game's driving prompts. Use the left stick to steer and RT / R2 to accelerate or LT / L2 to brake. With LARP keyboard driving enabled, use A / D to steer, W / S for the pedals and Space for the handbrake during normal driving.

For P2–P4, approach a vehicle and press F, Y or Triangle. Seat availability determines whether you drive or ride. Press the same button to exit.

| P2–P4 driver action | Keyboard | Xbox | PlayStation |
| --- | --- | --- | --- |
| Steer | A / D | Left stick | Left stick |
| Accelerate | W | RT | R2 |
| Brake, then reverse at low speed | S | LT | L2 |
| Handbrake | Space | A or RB | Cross or R1 |
| Strong acceleration on a straight | W with Left Shift | Press RT fully | Press R2 fully |

As a passenger, use your normal aim, fire, target switching and weapon cycling inputs. Drivers use the triggers for pedals.

## Testing

With a working co-op host, assign P1 a device and create at least one teammate. Open **Testing** and select **Control P2** (or another active player) or **Cycle next character**. Use the D-pad to navigate while the left stick moves the selected player. Select **Control P1** to return. This temporary handoff leaves saved assignments intact.

## Fallback shortcuts

**F8** and **Ctrl+6** are normal shortcuts. The following Ctrl combinations are enabled only when the menu system is unavailable. Simply closing the menu does not enable them.

| Shortcut | Action |
| --- | --- |
| Ctrl+0 | Cycle control when Testing is available |
| Ctrl+1 | Request creation in the first available slot |
| Ctrl+2 | Reunite the team |
| Ctrl+3 | Retry a failed removal, otherwise remove the highest-numbered active clone |
| Ctrl+7 / 8 / 9 | Cycle and save an available device for active P2 / P3 / P4 respectively, outside demo mode |
| Ctrl+Q / E / R | Request experimental NPC appearance borrowing for P2 / P3 / P4 respectively, on foot |

## Known limitations

The clones implement a subset of native actions. Host remapping for P1 does not redefine the plugin's clone shortcuts. Device assignment and live Testing depend on the co-op input host. If **Dynamic camera unavailable** appears, P1 retains native controls. See [known issues](README.md#known-issues--limitations) for gameplay and compatibility limits.
