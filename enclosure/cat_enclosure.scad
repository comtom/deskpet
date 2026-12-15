// ============================================================================
// DeskPet — Parametric Cat Enclosure (Print-Ready FDM Design)
// ============================================================================
// Two-part enclosure: main cat body shell + screw-on bottom base plate.
// Oriented flat on Z = 0 for direct FDM slicing (OrcaSlicer / PrusaSlicer / Bambu).
//
// Components accommodated:
//   - 0.96" I2C SSD1306 128x64 OLED (front face window + internal PCB pocket)
//   - ESP32 DevKit (WROOM-32 / ESP-12F) on internal base cradle
//   - Rotary encoder (EC11 / KY-040) mounted on right side wall
//   - Flying Fish MQ gas sensor behind left-side vent grille
//   - DHT11 temperature/humidity sensor behind rear upper vent grille
//   - USB power cable notch at rear base
//
// Usage:
//   Set `part` below (or pass `-D 'part="shell"'` on the OpenSCAD CLI):
//     "print_plate" : shell + base side-by-side on Z=0 (ready to slice)
//     "shell"       : main cat body only
//     "base"        : bottom plate only
//     "assembled"   : preview with base installed (cutaway optional)
// ============================================================================

part = "print_plate"; // ["print_plate", "shell", "base", "assembled"]
cutaway = false;      // set true in "assembled" mode to inspect interior

$fn = 48;

// ============================================================================
// PARAMETERS — tweak to resize or fit different hardware modules
// ============================================================================

wall      = 3.0;   // shell wall thickness (mm)
tolerance = 0.25;  // FDM fit clearance for base lip and holes (mm)

// --- Overall cat proportions ---
body_w     = 78;   // width (X) at base (mm)
body_d     = 70;   // depth (Y) at base (mm)
body_h     = 74;   // height (Z) to top of head, excluding ears (mm)
corner_r   = 14;   // horizontal corner rounding radius (mm)
top_dome_r = 10;   // top edge dome/fillet height (mm)

ear_h      = 19;   // ear height above head (mm)
ear_w      = 24;   // ear base width (mm)
ear_d      = 12;   // ear base depth (mm)
ear_x_off  = 20;   // ear X offset from center (mm)

paw_r      = 8;    // front paw radius (mm)
paw_x_off  = 20;   // front paw X offset from center (mm)

// --- OLED display (default: 0.96" SSD1306 128x64 I2C) ---
// For a 1.3" OLED, try win_w=31, win_h=17, pcb_w=36, pcb_h=34
oled_win_w = 26.0; // visible glass cutout width (mm)
oled_win_h = 15.0; // visible glass cutout height (mm)
oled_pcb_w = 28.5; // internal PCB pocket width (mm)
oled_pcb_h = 28.5; // internal PCB pocket height (mm)
oled_z     = 47.0; // center height of OLED window from Z=0 (mm)

// --- Rotary encoder (right side, +X wall) ---
enc_hole_d = 7.4;  // M7 threaded collar clearance (mm)
enc_boss_r = 10.5; // flat outer/inner boss radius (mm)
enc_z      = 34.0; // center height from Z=0 (mm)
enc_y      = 0.0;  // Y offset from center (mm)

// --- MQ gas sensor vent (left side, -X wall) ---
mq_vent_w  = 20.0; // vent area width along Y (mm)
mq_vent_h  = 20.0; // vent area height along Z (mm)
mq_z       = 36.0; // center height from Z=0 (mm)
mq_y       = 2.0;  // Y offset from center (mm)

// --- DHT11 sensor vent (back wall, +Y) ---
dht_vent_w = 14.0; // vent width along X (mm)
dht_vent_h = 18.0; // vent height along Z (mm)
dht_z      = 48.0; // center height from Z=0 (mm)
dht_x      = -6.0; // offset toward center-left on rear wall (clear of tail)

// --- USB cable notch (back wall, +Y, bottom) ---
usb_w      = 14.0; // cable pass-through width (mm)
usb_h      = 11.0; // cable pass-through height (mm)

// --- ESP32 DevKit cradle (on bottom base plate) ---
esp32_w    = 29.0; // DevKit width (X) (mm)
esp32_l    = 56.0; // DevKit length (Y) (mm)

// --- Base plate & M3 fasteners ---
base_thick   = 3.0; // base plate thickness (mm)
lip_h        = 2.5; // alignment lip height into shell (mm)
screw_hole_d = 3.4; // M3 clearance hole in base plate (mm)
screw_pilot_d= 2.7; // M3 self-tapping pilot hole in shell bosses (mm)
boss_r       = 4.5; // internal screw boss outer radius (mm)

// Screw boss XY offsets (4 inner corners, connected to shell walls)
boss_x = body_w/2 - wall - boss_r - 1.5;
boss_y = body_d/2 - wall - boss_r - 1.5;

// ============================================================================
// HELPER MODULES
// ============================================================================

// 2D rounded rectangle centered at origin
module rrect2d(w, d, r) {
    rr = min(r, w/2 - 0.1, d/2 - 0.1);
    offset(r = rr)
        square([w - 2*rr, d - 2*rr], center = true);
}

// Smooth cat torso/head volume sitting flat on Z = 0
// Vertical walls up to (h - dome_r) for clean flat component mounting, softly domed crown
module body_profile(w, d, h, r, dome_r) {
    hull() {
        // Flat base on Z = 0
        linear_extrude(height = 0.5)
            rrect2d(w, d, r);

        // Straight vertical walls up to start of top dome
        translate([0, 0, h - dome_r])
            linear_extrude(height = 0.5)
                rrect2d(w, d, r);

        // Softly rounded crown
        translate([0, 0, h - 0.5])
            linear_extrude(height = 0.5)
                rrect2d(w - dome_r * 1.4,
                        d - dome_r * 1.4,
                        max(2, r - dome_r * 0.6));
    }
}

// Single cat ear (left/right mirrored by X sign)
module cat_ear(side = 1) {
    base_z = body_h - top_dome_r * 0.8;
    translate([side * ear_x_off, -2, base_z])
        rotate([0, side * 12, 0]) {
            difference() {
                // Outer rounded triangular ear
                hull() {
                    // Wide base embedded into head
                    translate([0, 0, -4])
                        scale([ear_w/2, ear_d/2, 2])
                            sphere(r = 1);
                    // Rounded ear tip
                    translate([0, 0, ear_h])
                        sphere(r = 2.8);
                }
                // Cute shallow inner-ear indent on front (-Y)
                translate([0, -ear_d/2 + 0.8, ear_h * 0.50])
                    rotate([16, 0, 0])
                        scale([ear_w * 0.28, 2.4, ear_h * 0.36])
                            sphere(r = 1);
            }
        }
}

// Front paw resting flat on Z = 0
module front_paw(side = 1) {
    intersection() {
        translate([side * paw_x_off, -body_d/2 + 2, paw_r * 0.55])
            scale([1.15, 1.35, 0.75])
                sphere(r = paw_r);
        // Keep strictly Z >= 0 so bed adhesion is perfectly flat
        translate([0, 0, 50])
            cube([200, 200, 100], center = true);
    }
}

// Cute curved tail hugging the rear (+Y) wall so right-side encoder stays unobstructed
module cat_tail() {
    tail_pts = [
        [ 10, body_d/2 - 2,  4.0, 5.2],
        [ 20, body_d/2 + 3,  6.5, 4.8],
        [ 27, body_d/2 + 5, 13.0, 4.5],
        [ 29, body_d/2 + 4, 22.0, 4.2],
        [ 26, body_d/2 + 3, 31.0, 3.8],
        [ 22, body_d/2 + 3, 38.0, 3.5]
    ];
    intersection() {
        union() {
            for (i = [0 : len(tail_pts) - 2]) {
                p1 = tail_pts[i];
                p2 = tail_pts[i + 1];
                hull() {
                    translate([p1[0], p1[1], p1[2]]) sphere(r = p1[3]);
                    translate([p2[0], p2[1], p2[2]]) sphere(r = p2[3]);
                }
            }
        }
        // Trim bottom flush with Z = 0
        translate([0, 0, 50])
            cube([200, 200, 100], center = true);
    }
}

// Vertical vent grille slots (punched through a wall)
module vent_slots(w, h, depth, num_slots = 5, slot_w = 2.0) {
    pitch = w / num_slots;
    for (i = [0 : num_slots - 1]) {
        x_pos = -w/2 + pitch * (i + 0.5);
        translate([x_pos, 0, 0])
            hull() {
                translate([0, 0,  h/2 - slot_w/2]) rotate([90, 0, 0]) cylinder(d = slot_w, h = depth, center = true);
                translate([0, 0, -h/2 + slot_w/2]) rotate([90, 0, 0]) cylinder(d = slot_w, h = depth, center = true);
            }
    }
}

// ============================================================================
// MAIN CAT SHELL
// ============================================================================

module cat_shell() {
    difference() {
        union() {
            // 1. Main body shell
            body_profile(body_w, body_d, body_h, corner_r, top_dome_r);

            // 2. Left & right ears
            cat_ear(-1);
            cat_ear(1);

            // 3. Front paws (flat on build plate)
            front_paw(-1);
            front_paw(1);

            // 4. Curved tail on rear-right
            cat_tail();

            // 5. Flat rotary encoder boss on right side (+X)
            translate([body_w/2 - 3, enc_y, enc_z])
                rotate([0, 90, 0])
                    cylinder(r = enc_boss_r, h = 4.5);
        }

        // --- Hollow interior cavity (open at bottom Z = 0) ---
        translate([0, 0, -0.5])
            body_profile(
                body_w - 2 * wall,
                body_d - 2 * wall,
                body_h - wall + 0.5,
                max(4, corner_r - wall),
                max(4, top_dome_r - wall * 0.5)
            );

        // --- OLED front viewing window (-Y wall) ---
        // Beveled front cutout
        translate([0, -body_d/2 + wall/2, oled_z])
            hull() {
                // Inner aperture (exact visible screen size)
                translate([0, wall + 2, 0])
                    cube([oled_win_w, 0.2, oled_win_h], center = true);
                // Slightly chamfered outer opening for wide viewing angle
                translate([0, -wall - 2, 0])
                    cube([oled_win_w + 2.4, 0.2, oled_win_h + 2.4], center = true);
            }

        // Internal OLED PCB recess (thins front wall slightly so glass sits flush)
        translate([0, -body_d/2 + wall + 0.5, oled_z])
            cube([oled_pcb_w + 2 * tolerance, 3.0, oled_pcb_h + 2 * tolerance], center = true);

        // --- Rotary encoder through-hole (+X wall) ---
        translate([body_w/2 - 12, enc_y, enc_z])
            rotate([0, 90, 0])
                cylinder(d = enc_hole_d, h = 20);

        // --- MQ gas sensor vent grille (-X wall) ---
        translate([-body_w/2 + wall/2, mq_y, mq_z])
            rotate([0, 0, 90])
                vent_slots(mq_vent_w, mq_vent_h, wall + 12, num_slots = 5, slot_w = 2.2);

        // --- DHT11 temp/humidity vent grille (+Y back wall) ---
        translate([dht_x, body_d/2 - wall/2, dht_z])
            vent_slots(dht_vent_w, dht_vent_h, wall + 12, num_slots = 4, slot_w = 2.0);

        // --- USB cable pass-through arch (+Y back wall, Z = 0) ---
        translate([0, body_d/2 - wall/2, 0])
            hull() {
                translate([0, 0, usb_h - usb_w/2])
                    rotate([90, 0, 0])
                        cylinder(d = usb_w, h = wall + 12, center = true);
                translate([0, 0, 0.5])
                    cube([usb_w, wall + 12, 1.0], center = true);
            }

        // --- Cute little cat whiskers / nose accent below OLED (shallow 0.6mm relief) ---
        // Tiny triangle nose
        translate([0, -body_d/2 + 0.6, oled_z - oled_win_h/2 - 6])
            rotate([90, 0, 0])
                linear_extrude(height = 2.0)
                    polygon([[-2.2, 1.2], [2.2, 1.2], [0, -1.6]]);
    }

    // --- Add internal corner M3 screw bosses (flat on Z = 0, bridged to shell corners) ---
    difference() {
        intersection() {
            // Keep bosses strictly inside the outer body profile
            body_profile(body_w - 0.2, body_d - 0.2, body_h, corner_r, top_dome_r);
            union() {
                for (sx = [-1, 1], sy = [-1, 1]) {
                    hull() {
                        translate([sx * boss_x, sy * boss_y, 0])
                            cylinder(r = boss_r, h = 11.0);
                        // Anchor directly into the adjacent shell walls
                        translate([sx * (body_w/2 - wall/2), sy * boss_y, 0])
                            cylinder(r = boss_r * 0.8, h = 11.0);
                        translate([sx * boss_x, sy * (body_d/2 - wall/2), 0])
                            cylinder(r = boss_r * 0.8, h = 11.0);
                    }
                }
            }
        }
        // Screw pilot holes from Z = 0
        for (sx = [-1, 1], sy = [-1, 1]) {
            translate([sx * boss_x, sy * boss_y, -0.5])
                cylinder(d = screw_pilot_d, h = 10.0);
        }
    }
}

// ============================================================================
// BOTTOM BASE PLATE (screws onto bottom of shell, holds ESP32 DevKit)
// ============================================================================

module base_plate() {
    inner_w = body_w - 2 * wall - 2 * tolerance;
    inner_d = body_d - 2 * wall - 2 * tolerance;
    inner_r = max(3, corner_r - wall - tolerance);

    difference() {
        union() {
            // Main flat bottom plate matching shell outer footprint
            linear_extrude(height = base_thick)
                rrect2d(body_w - 0.4, body_d - 0.4, corner_r - 0.2);

            // Alignment step lip (sits inside the shell walls, cleared around corner bosses)
            translate([0, 0, base_thick])
                difference() {
                    linear_extrude(height = lip_h)
                        rrect2d(inner_w, inner_d, inner_r);
                    translate([0, 0, -0.5])
                        linear_extrude(height = lip_h + 1)
                            rrect2d(inner_w - 4.0, inner_d - 4.0, max(2, inner_r - 2.0));
                    // Clear lip around the 4 corner screw bosses
                    for (sx = [-1, 1], sy = [-1, 1]) {
                        translate([sx * boss_x, sy * boss_y, -0.5])
                            cylinder(r = boss_r + 1.5, h = lip_h + 2);
                    }
                }

            // ESP32 DevKit cradle rails (holds board centered, USB toward +Y rear notch)
            rail_h = 4.0;
            rail_t = 2.0;
            for (sx = [-1, 1]) {
                translate([sx * (esp32_w/2 + rail_t/2 + tolerance), 2, base_thick + rail_h/2])
                    cube([rail_t, esp32_l - 8, rail_h], center = true);
            }
            // Front stop for ESP32
            translate([0, 2 - esp32_l/2 - rail_t/2, base_thick + rail_h/2])
                cube([esp32_w * 0.6, rail_t, rail_h], center = true);
        }

        // 4 M3 screw clearance holes with countersink on Z = 0 face
        for (sx = [-1, 1], sy = [-1, 1]) {
            translate([sx * boss_x, sy * boss_y, -0.5])
                cylinder(d = screw_hole_d, h = base_thick + lip_h + 2);
            // Countersink cone
            translate([sx * boss_x, sy * boss_y, -0.05])
                cylinder(d1 = 6.2, d2 = screw_hole_d, h = 1.8);
        }

        // Bottom ventilation slots under ESP32
        for (i = [-2 : 2]) {
            translate([i * 5.0, 2, -0.5])
                hull() {
                    translate([0,  14, 0]) cylinder(d = 2.4, h = base_thick + 2);
                    translate([0, -14, 0]) cylinder(d = 2.4, h = base_thick + 2);
                }
        }

        // Clear the alignment lip at the rear USB notch so cable passes freely
        translate([0, inner_d/2, base_thick + lip_h/2])
            cube([usb_w + 2, 10, lip_h + 2], center = true);
    }
}

// ============================================================================
// RENDER SELECTION
// ============================================================================

if (part == "shell") {
    cat_shell();
} else if (part == "base") {
    base_plate();
} else if (part == "print_plate") {
    // Both parts laid out side-by-side on Z = 0, ready for a single print job
    cat_shell();
    translate([body_w + 18, 0, 0])
        base_plate();
} else if (part == "assembled") {
    difference() {
        union() {
            color("Wheat") translate([0, 0, base_thick]) cat_shell();
            color("SandyBrown") base_plate();
        }
        if (cutaway) {
            translate([50, -50, 50])
                cube([100, 100, 150], center = true);
        }
    }
}
