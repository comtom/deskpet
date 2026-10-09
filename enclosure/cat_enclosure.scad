// Cat Enclosure for ESP32 DeskPet
// Editable parametric design — change values at top, preview (F5), export STL (File → Export → STLa)
// Components: OLED face, ESP32 chest cavity, DHT11 back port, MQ4 side port, rotary encoder tail shaft

// ============================================================
// PARAMETERS — tweak these to resize or reposition components
// ============================================================

wall = 3;            // wall thickness (mm), min 2 for FDM reliability
tolerance = 0.2;     // clearance for screws/inserts/shafts

// --- Overall cat proportions ---
body_w = 90;         // body width (X)
body_l = 65;         // body depth (Z, front-to-back)
body_h_base = 38;    // body height at base
body_h_top = 82;     // body height at shoulders

head_r = 30;         // head sphere radius
ear_h = 18;          // ear height above head
ear_w = 10;          // ear base width

arm_w = 14;          // front arm width
arm_l = 28;          // front arm length (paw reach)
leg_r = 11;          // back leg radius

tail_len = 50;       // tail length from body
tail_r = 6;          // tail base radius, tapers to encoder shaft
tail_angle = 35;     // tail angle above horizontal (deg)

// --- Component dimensions ---
oled_w = 52;         // OLED screen width (Wemos SSD1306 128x64 module ~53x29)
oled_h = 28;
oled_d = 2;          // cutout depth into wall

esp32_w = 51;        // ESP32 DevKit module width
esp32_h = 76;        // ESP32 height (without headers)
esp32_d = 80;        // ESP32 length
esp32_x_off = -14;   // X offset from center (left side of chest)
esp32_y_off = -10;   // Z offset from body front

dht_w = 15;          // DHT11 module width
dht_h = 15;
dht_d = 6;           // hole depth into back wall

mq_w = 14;           // MQ-4 sensor width
mq_h = 14;
mq_d = 6;            // hole depth into side wall

encoder_shaft_r = 3.5;  // rotary encoder shaft diameter (standard ~6mm → radius 3)
encoder_mount_r = 8;    // mount boss radius for encoder base

// --- Positions ---
head_z = body_h_top - 2;   // head top Z position (above body)
oled_x = 0;                // OLED centered on face
oled_y = 16;               // OLED Y offset from front
oled_z = body_h_top - 18;  // OLED center height

// ============================================================
// HELPER FUNCTIONS
// ============================================================

// Rounded box: size=[x,y,z], r=fillet radius
module rounded_box(size, r) {
    sx = size[0] - 2*r;
    sy = size[1] - 2*r;
    sz = size[2] - 2*r;

    hull() {
        translate([r, r, r])   sphere(r);
        translate([sx+r, r, r]) sphere(r);
        translate([r, sy+r, r]) sphere(r);
        translate([sx+r, sy+r, r]) sphere(r);
        translate([r, r, sz+r]) sphere(r);
        translate([sx+r, r, sz+r]) sphere(r);
        translate([r, sy+r, sz+r]) sphere(r);
        translate([sx+r, sy+r, sz+r]) sphere(r);
    }
}

// Chamfered cylinder for cutout edges
module chamfer_cylinder(r_top, r_bot, h, chamfer=1) {
    r_mid = (r_top + r_bot) / 2;
    hull() {
        cylinder(r=r_top, h=chamfer/2);
        translate([0, 0, h-chamfer/2])
            cylinder(r=r_bot, h=chamfer/2);
    }
}

// ============================================================
// CAT BODY SHELL (main volume)
// ============================================================

module cat_body() {
    union() {
        // --- Body: tapered capsule ---
        translate([0, 0, body_h_base])
            difference() {
                // Outer body shape
                hull() {
                    // Top ring (shoulders)
                    translate([0, 0, body_h_top - body_h_base])
                        cylinder(r = body_w/2 - 4, h=1);
                    // Bottom ring (base)
                    cylinder(r = body_w/2, h=1);
                }

                // Inner hollow (wall thickness)
                translate([0, 0, wall])
                    cylinder(
                        r = body_w/2 - wall - 4,
                        h = body_h_top - body_h_base - wall
                    );
            }

        // --- Head: sphere on top ---
        translate([0, head_z, -body_l/2 + 5])
            sphere(r = head_r);

        // --- Ears: cones on head ---
        // Left ear
        translate([-14, head_z + head_r - 6, -body_l/2 + 3])
            rotate([0, 0, 15])
                cylinder(r1=ear_w/2, r2=2, h=ear_h);

        // Right ear
        translate([14, head_z + head_r - 6, -body_l/2 + 3])
            rotate([0, 0, -15])
                cylinder(r1=ear_w/2, r2=2, h=ear_h);

        // --- Front arms (paws at front-bottom) ---
        // Left arm
        translate([-body_w/2 + 8, arm_l/2, 6])
            rotate([0, -30, 0])
                cylinder(r = arm_w/2, h = arm_l);

        // Right arm
        translate([body_w/2 - 8, arm_l/2, 6])
            rotate([0, -30, 0])
                cylinder(r = arm_w/2, h = arm_l);

        // --- Back legs (supporting sides) ---
        // Left leg
        translate([-body_w/2 + 10, -5, body_h_base + 10])
            cylinder(r = leg_r, h = body_h_base - 10);

        // Right leg
        translate([body_w/2 - 10, -5, body_h_base + 10])
            cylinder(r = leg_r, h = body_h_base - 10);

        // --- Tail: curved tube extending right and up ---
        $fn = 32;
        tail_end_x = tail_len * cos(tail_angle);
        tail_end_z = tail_len * sin(tail_angle);

        // Body attachment point (right side of body)
        translate([body_w/2 - 6, 0, body_h_base + 15])
            rotate([0, tail_angle, 0])
                cylinder(r1=tail_r+2, r2=tail_r, h=20);

        // Tail segments (curved path)
        num_seg = 8;
        for (i = [0:num_seg-1]) {
            t = i / num_seg;
            seg_x = (body_w/2 - 6 + tail_end_x * t);
            seg_z = body_h_base + 15 + tail_end_z * t;
            // Slight curve: add sine offset for natural bend
            seg_y = sin(t * PI) * 8;
            seg_r = tail_r * (1 - t * 0.4);

            translate([seg_x, seg_y, seg_z])
                cylinder(r=seg_r, h=12);
        }

        // --- Encoder mount at tail tip ---
        translate([body_w/2 - 6 + tail_end_x, sin(PI)*8, body_h_base + 15 + tail_end_z])
            difference() {
                cylinder(r = encoder_mount_r, h = 8);
                // Shaft hole through center
                translate([0, 0, -1])
                    cylinder(
                        r = encoder_shaft_r + tolerance,
                        h = 12
                    );
            }
    }
}

// ============================================================
// COMPONENT CUTOUTS (subtracted from body)
// ============================================================

module cutouts() {
    // --- OLED screen window (face center) ---
    translate([oled_x, oled_y + oled_d/2, oled_z])
        difference() {
            let (box = [oled_w + 4, oled_d + 2, oled_h + 4])
                rounded_box(box, 3);

            // Chamfer on front face for screen visibility
            translate([0, -tolerance, 0])
                rotate([15, 0, 0])
                    let (box = [oled_w + 2, oled_d + 4, oled_h + 2])
                        rounded_box(box, 2);
        }

    // --- ESP32 board cavity (inside chest) ---
    translate([esp32_x_off, esp32_y_off, body_h_base + 5])
        let (box = [esp32_w + wall*2, esp32_d + wall*2, esp32_h + wall*2])
            rounded_box(box, 4);

    // --- DHT11 sensor port (back of body) ---
    translate([0, -body_l/2 - dht_d/2 + 2, body_h_top * 0.55])
        difference() {
            let (box = [dht_w + 4, dht_d + 2, dht_h + 4])
                rounded_box(box, 2);

            // Small holes for sensor element exposure
            translate([0, -dht_d/2, 0])
                cylinder(r=1.5, h=dht_d+2, $fn=8);
        }

    // --- MQ-4 gas sensor port (side of body) ---
    translate([body_w/2 + mq_d/2 - 2, -5, body_h_base + 20])
        difference() {
            let (box = [mq_d + 2, mq_w + 4, mq_h + 4])
                rounded_box(box, 2);

            // Grille holes for gas diffusion
            for (i = [-1:1]) {
                translate([0, i*4, 0])
                    cylinder(r=1.2, h=mq_d+3, $fn=6);
            }
        }

    // --- Hall effect magnet slot (back of chest area) ---
    // Slot where user holds magnet to trigger sensor
    translate([esp32_x_off + 5, body_l/4, body_h_base + esp32_h/2])
        let (box = [16, 10, 20])
            rounded_box(box, 3);

    // --- Cable pass-through (bottom rear) ---
    translate([0, -body_l/2 - 2, 4])
        cylinder(r=5, h=10);
}

// ============================================================
// MAIN: body minus cutouts
// ============================================================

module enclosure() {
    difference() {
        cat_body();
        cutouts();
    }
}

// Render with color for preview
enclosure();

// ============================================================
// LEGEND (commented out, uncomment to see component positions)
// ============================================================
/*
// OLED face (blue wireframe)
translate([0, 18, body_h_top - 18])
    color("cyan", 0.3)
        box = [oled_w + 2, 1, oled_h + 2];
        rounded_box(box, 3);

// ESP32 board (green wireframe)
translate([esp32_x_off, esp32_y_off, body_h_base + 5])
    color("lime", 0.3)
        box = [esp32_w, esp32_d, esp32_h];
        rounded_box(box, 4);

// DHT11 (orange wireframe)
translate([0, -body_l/2 - 2, body_h_top * 0.55])
    color("orange", 0.3)
        box = [dht_w, dht_d + 2, dht_h];
        rounded_box(box, 2);

// MQ-4 (red wireframe)
translate([body_w/2 + 1, -5, body_h_base + 20])
    color("red", 0.3)
        box = [mq_d + 2, mq_w, mq_h];
        rounded_box(box, 2);

// Encoder (magenta wireframe at tail tip)
translate([body_w/2 - 6 + tail_len*cos(tail_angle), sin(PI)*8, body_h_base + 15 + tail_len*sin(tail_angle)])
    color("magenta", 0.3)
        cylinder(r=encoder_mount_r+1, h=10);
*/
