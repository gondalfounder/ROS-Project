import docx
from docx.shared import Inches, Pt, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.oxml import parse_xml
from docx.oxml.ns import nsdecls

def create_proposal_docx(output_path):
    doc = docx.Document()

    # Page Margins
    for section in doc.sections:
        section.top_margin = Inches(1.0)
        section.bottom_margin = Inches(1.0)
        section.left_margin = Inches(1.0)
        section.right_margin = Inches(1.0)

    # Colors
    COLOR_PRIMARY = RGBColor(0, 51, 102)     # Deep Navy Blue
    COLOR_SECONDARY = RGBColor(70, 70, 70)  # Charcoal
    COLOR_ACCENT = RGBColor(0, 102, 204)    # Bright Navy
    HEX_HEADER_BG = '003366'
    HEX_ZEBRA = 'F4F6F9'

    def set_cell_background(cell, fill_hex):
        tcPr = cell._tc.get_or_add_tcPr()
        shd = parse_xml(f'<w:shd {nsdecls("w")} w:fill="{fill_hex}"/>')
        tcPr.append(shd)

    def set_table_borders(table):
        tblPr = table._tbl.tblPr
        borders = parse_xml(f'<w:tblBorders {nsdecls("w")}>'
                            f'<w:top w:val="single" w:sz="4" w:space="0" w:color="CCCCCC"/>'
                            f'<w:bottom w:val="single" w:sz="4" w:space="0" w:color="CCCCCC"/>'
                            f'<w:insideH w:val="single" w:sz="4" w:space="0" w:color="E0E0E0"/>'
                            f'<w:insideV w:val="none"/>'
                            f'<w:left w:val="none"/>'
                            f'<w:right w:val="none"/>'
                            f'</w:tblBorders>')
        tblPr.append(borders)

    # Title
    title_p = doc.add_paragraph()
    title_p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    title_p.paragraph_format.space_before = Pt(0)
    title_p.paragraph_format.space_after = Pt(4)
    run_title = title_p.add_run('ACADEMIC PROJECT PROPOSAL')
    run_title.font.name = 'Calibri'
    run_title.font.size = Pt(13)
    run_title.font.bold = True
    run_title.font.color.rgb = COLOR_ACCENT

    sub_p = doc.add_paragraph()
    sub_p.alignment = WD_ALIGN_PARAGRAPH.CENTER
    sub_p.paragraph_format.space_after = Pt(14)
    run_sub = sub_p.add_run('Autonomous GPS-Denied Quadcopter Drone with ROS 2 Companion Computer Architecture, Precision Landing, and Payload Delivery Mechanism')
    run_sub.font.name = 'Calibri'
    run_sub.font.size = Pt(17)
    run_sub.font.bold = True
    run_sub.font.color.rgb = COLOR_PRIMARY

    # Metadata Box / Table
    meta_table = doc.add_table(rows=7, cols=2)
    meta_table.alignment = WD_TABLE_ALIGNMENT.CENTER
    set_table_borders(meta_table)

    metadata = [
        ('Course / Subject:', 'Robot Operating System (ROS) / Autonomous Mobile Robotics'),
        ('Degree Program:', 'BS Robotics & Intelligent Systems / Artificial Intelligence'),
        ('Target Platform:', 'ROS 2 (Humble Hawksbill) on Ubuntu 22.04 LTS'),
        ('High-Level Controller:', 'Raspberry Pi 4 / 5 (Companion Computer)'),
        ('Flight Microcontroller:', 'ESP32 Dev Module (Real-Time Dual-Core 240MHz)'),
        ('Key Hardware & Sensors:', '4x BLDC Motors + SimonK ESCs, SG90 Servo, MPU6050, BMP180, Downward Cam, USB Joystick'),
        ('Primary Requirement:', 'Autonomous Takeoff, Station Keeping, Payload Delivery, and Precision Landing')
    ]

    for idx, (label, val) in enumerate(metadata):
        row = meta_table.rows[idx]
        c0 = row.cells[0]
        c1 = row.cells[1]
        c0.width = Inches(2.2)
        c1.width = Inches(4.3)
        p0 = c0.paragraphs[0]
        r0 = p0.add_run(label)
        r0.font.bold = True
        r0.font.size = Pt(9.5)
        r0.font.color.rgb = COLOR_PRIMARY
        p1 = c1.paragraphs[0]
        r1 = p1.add_run(val)
        r1.font.size = Pt(9.5)
        set_cell_background(c0, 'F0F4F8')
        set_cell_background(c1, 'FFFFFF')

    doc.add_paragraph().paragraph_format.space_after = Pt(10)

    def add_heading_1(text):
        h = doc.add_paragraph()
        h.paragraph_format.space_before = Pt(16)
        h.paragraph_format.space_after = Pt(6)
        h.paragraph_format.keep_with_next = True
        r = h.add_run(text)
        r.font.name = 'Calibri'
        r.font.size = Pt(13)
        r.font.bold = True
        r.font.color.rgb = COLOR_PRIMARY
        return h

    def add_heading_2(text):
        h = doc.add_paragraph()
        h.paragraph_format.space_before = Pt(10)
        h.paragraph_format.space_after = Pt(4)
        h.paragraph_format.keep_with_next = True
        r = h.add_run(text)
        r.font.name = 'Calibri'
        r.font.size = Pt(11)
        r.font.bold = True
        r.font.color.rgb = COLOR_ACCENT
        return h

    def add_body(text, bold_prefix=None):
        p = doc.add_paragraph()
        p.paragraph_format.space_after = Pt(5)
        p.paragraph_format.line_spacing = 1.15
        if bold_prefix:
            r_pre = p.add_run(bold_prefix)
            r_pre.font.bold = True
            r_pre.font.size = Pt(10)
            r_pre.font.color.rgb = COLOR_SECONDARY
        r = p.add_run(text)
        r.font.size = Pt(10)
        r.font.color.rgb = COLOR_SECONDARY
        return p

    def add_bullet(text, bold_prefix=None):
        p = doc.add_paragraph(style='List Bullet')
        p.paragraph_format.space_after = Pt(3)
        p.paragraph_format.line_spacing = 1.15
        if bold_prefix:
            r_pre = p.add_run(bold_prefix)
            r_pre.font.bold = True
            r_pre.font.size = Pt(10)
            r_pre.font.color.rgb = COLOR_SECONDARY
        r = p.add_run(text)
        r.font.size = Pt(10)
        r.font.color.rgb = COLOR_SECONDARY
        return p

    # 1. Executive Summary
    add_heading_1('1. Executive Summary')
    add_body('This project presents the design, architectural integration, and flight deployment of an autonomous quadcopter drone operating reliably in GPS-denied environments. The system adopts an industry-standard two-tier Companion Computer Architecture: a Raspberry Pi running the Robot Operating System 2 (ROS 2 Humble) acts as the high-level brain responsible for visual perception, mission state estimation, and path execution. Simultaneously, an ESP32 microcontroller executes real-time 250 Hz closed-loop attitude PID stabilization, sensor acquisition (MPU-6050 & BMP-180), and motor ESC modulation.')
    add_body('The project strictly fulfills all instructor-specified requirements:')
    add_bullet(' Raspberry Pi running ROS 2 Humble executing mission control nodes.', 'Controller: ')
    add_bullet(' ESP32 DevKit running hard real-time sensor sampling, attitude control, and ESC PWM.', 'Microcontroller: ')
    add_bullet(' Micro-servo mechanism (SG90) dedicated to an autonomous delivery drop latch.', 'Actuator: ')
    add_bullet(' Dual-analog USB gamepad providing real-time pilot override and emergency motor cutoff.', 'Joystick / Human Interface: ')
    add_bullet(' Full autonomous execution of Pre-flight Ground Calibration, Smooth Takeoff to 1.0 m setpoint, Hover/Station Keeping, Autonomous Payload Release, and Controlled Precision Landing.', 'Mandatory Acceptance Scenario: ')

    # 2. Motivation & Background
    add_heading_1('2. Motivation & Background')
    add_body('Unmanned Aerial Vehicles (UAVs) have transformed disaster management, medical supply logistics, and search-and-rescue. However, conventional multirotors rely heavily on external Global Positioning System (GPS) signals. In indoor facilities, warehouses, or urban canyons, GPS signals suffer severe attenuation or destructive multipath reflections, rendering standard GPS drones inoperable.')
    add_body('Drawing inspiration from advanced autonomous competitions (such as the ISRO IROC GPS-Denied Autonomous UAV Challenge and empirical studies from autonomous UAV frameworks like Project Hawk), this project implements a localized, self-contained sensor fusion architecture. By pairing high-speed barometric altimetry (BMP-180) with optical target tracking and real-time inertial balance (MPU-6050), the quadcopter achieves fully autonomous mission capability without any external satellite infrastructure.')

    # 3. Project Objectives
    add_heading_1('3. Project Objectives')
    add_bullet('Design and validate a high-frequency, packet-delimited bidirectional serial link between Raspberry Pi (ROS 2) and ESP32 at 115200 / 921600 baud.', '1. Companion-Flight Controller Link: ')
    add_bullet('Implement 250 Hz PID attitude stabilization on the ESP32 using MPU-6050 feedback alongside relative barometric altitude estimation (0.0 to 5.0 m) via BMP-180.', '2. Real-Time Flight Dynamics: ')
    add_bullet('Develop a ROS 2 Finite State Machine managing autonomous takeoff, altitude hold at 1.0 m, station keeping, servo drop actuation, and controlled soft landing.', '3. Autonomous Flight State Machine: ')
    add_bullet('Integrate a downward-facing camera processing OpenCV ArUco markers to eliminate lateral drift and guarantee precision landing pad alignment.', '4. GPS-Denied Visual Target Docking: ')
    add_bullet('Enforce a deterministic human-in-the-loop safety protocol where physical joystick intervention instantly overrides autonomous routines via an Override Latch.', '5. Multi-Layer Safety & Failsafe: ')

    # 4. Hardware Architecture & Bill of Materials
    add_heading_1('4. Hardware Architecture & Bill of Materials (BOM)')
    add_body('The system integrates carefully selected components optimized for payload capability, computational balance, and sensor fidelity:')

    bom_table = doc.add_table(rows=12, cols=3)
    bom_table.alignment = WD_TABLE_ALIGNMENT.CENTER
    set_table_borders(bom_table)

    headers = ['Component', 'Specification / Part', 'Role in Autonomous System']
    for c_idx, h_text in enumerate(headers):
        cell = bom_table.rows[0].cells[c_idx]
        p = cell.paragraphs[0]
        r = p.add_run(h_text)
        r.font.bold = True
        r.font.size = Pt(9.5)
        r.font.color.rgb = RGBColor(255, 255, 255)
        set_cell_background(cell, HEX_HEADER_BG)

    bom_data = [
        ('Companion Computer', 'Raspberry Pi 4B (4GB) / Pi 5', 'Runs ROS 2 Humble, OpenCV Vision, & Mission Controller'),
        ('Flight Microcontroller', 'ESP32 WROOM-32 Dev Module', 'Runs 250Hz Attitude PID, BMP180 Altitude, & ESC PWM'),
        ('Airframe', 'F450 Quad-X Glass Fiber Frame', 'Rigid platform with integrated power distribution board'),
        ('Propulsion Motors', '4x A2212 2200KV BLDC Motors', 'Provides lift generation (2x CW, 2x CCW configuration)'),
        ('Speed Controllers', '4x 30A SimonK ESCs', 'Fast linear motor throttle modulation via PWM'),
        ('Propellers', '1045 Standard & 1045R Reverse', 'High-efficiency 10-inch matched multirotor blades'),
        ('Inertial Sensor (IMU)', 'MPU-6050 (6-DOF Accel + Gyro)', 'Attitude angle estimation (Roll, Pitch, Yaw) via I2C'),
        ('Barometer Sensor', 'BMP-180 Digital Barometer', 'High-precision relative altitude measurement via I2C'),
        ('Optical Camera', 'Pi Camera Module v2 / USB Cam', 'Downward-facing target acquisition for ArUco docking'),
        ('Payload Actuator', 'TowerPro SG90 Micro Servo (9g)', 'Actuates mechanical latch from 0 deg (hold) to 90 deg (drop)'),
        ('Power & Regulation', '3S 11.1V LiPo + 5V 3A UBEC', 'Main propulsion supply & regulated 5V power for Raspberry Pi')
    ]

    for r_idx, row_data in enumerate(bom_data, start=1):
        row = bom_table.rows[r_idx]
        bg_color = HEX_ZEBRA if r_idx % 2 == 1 else 'FFFFFF'
        for c_idx, val in enumerate(row_data):
            cell = row.cells[c_idx]
            p = cell.paragraphs[0]
            r = p.add_run(val)
            r.font.size = Pt(8.5)
            r.font.color.rgb = COLOR_SECONDARY
            set_cell_background(cell, bg_color)

    # 5. Software Architecture
    add_heading_1('5. Software Architecture (ROS 2 Humble Stack)')
    add_body('The companion computer software is organized as an ament_python ROS 2 package titled drone_autonomous_ros:')
    add_bullet('Manages the bidirectional USB-Serial protocol. Publishes telemetry topic /drone/telemetry (attitude, altitude, armed status) and subscribes to command topics (/drone/cmd, /drone/servo).', 'esp32_bridge_node: ')
    add_bullet('Subscribes to standard /joy messages. Maps buttons for Autonomous Takeoff (Btn A), Autonomous Land (Btn B), Payload Drop (Btn X), and Emergency Cutoff (R-Bumper). Displaces sticks to trip the Override Latch.', 'joy_teleop_node: ')
    add_bullet('Captures downward camera video at 30 FPS. Computes marker position error vectors (dX, dY) relative to image center and feeds corrections to position controller.', 'vision_landing_node: ')
    add_bullet('Coordinates the high-level finite state machine: Ground Calibration -> Takeoff -> Station Keeping -> Payload Drop -> Precision Descent -> Touchdown Disarm.', 'autonomous_mission_node: ')

    add_heading_2('Serial Communication Protocol')
    add_body('Deterministic, frame-delimited ASCII strings ensure zero parsing errors over serial:')
    add_body('Format: <CMD,roll,pitch,yaw,throttle,servo_angle,flight_mode>   |  Example: <CMD,0.0,0.0,0.0,1460,90,HOVER>', 'RPi to ESP32 Command: ')
    add_body('Format: <TELE,roll,pitch,yaw,altitude,armed_status,error_code>   |  Example: <TELE,0.2,-0.1,14.2,1.04,1,0>', 'ESP32 to RPi Telemetry: ')

    # 6. Autonomous Mission Workflow
    add_heading_1('6. Autonomous Mission Scenario Workflow')
    add_bullet('Drone placed flat on landing pad. BMP-180 zero-calibrated to relative 0.0 m. Pre-arm checks pass. Motors armed to 1180 us idle speed.', 'Phase 1 - Ground Initialization: ')
    add_bullet('Throttle spools smoothly up to 1460 us with slew-rate limiting (+20 us / 50 ms) to escape ground effect. BMP-180 tracks climb to 1.0 m target height and enters altitude hold.', 'Phase 2 - Autonomous Takeoff: ')
    add_bullet('Downward camera acquires ArUco landing marker. Position corrections hold drone directly above target coordinates.', 'Phase 3 - Target Lock & Station Keeping: ')
    add_bullet('Mission controller issues servo command (90 deg). Mechanical latch opens, safely dropping the payload onto the target. 2.0 second dwell confirms delivery.', 'Phase 4 - Autonomous Payload Delivery: ')
    add_bullet('Attitude commanded to dead-level 0.0 deg. Throttle linearly ramps down from 1460 us to 1240 us. Touchdown confirmed when altitude <= 0.15 m.', 'Phase 5 - Autonomous Precision Landing: ')
    add_bullet('Motors immediately cutoff to 1000 us. System disarms and reports Mission Completed to ground station.', 'Phase 6 - Touchdown & Disarm: ')

    # 7. Safety Protocols
    add_heading_1('7. Safety Protocols & Risk Mitigation')
    add_bullet('A hardware rate limiter in ESP32 firmware strictly prevents rapid throttle spikes, eliminating risk of ceiling impacts.', 'Throttle Slew-Rate Limiter: ')
    add_bullet('Human joystick commands immediately break autonomous routines. If the pilot deflects the pitch/roll stick, autonomous control instantly latches into manual flight.', 'Transmitter Override Latch: ')
    add_bullet('If USB serial communication ceases for >500 ms, ESP32 auto-levels and executes a controlled emergency descent and motor shutdown.', 'Communication Watchdog: ')
    add_bullet('Dedicated joystick button instantly commands 1000 us to all 4 ESCs regardless of system state.', 'Hardware Kill Switch: ')

    # 8. Project Implementation Milestones
    add_heading_1('8. Project Implementation Plan & Milestones')

    mile_table = doc.add_table(rows=7, cols=3)
    mile_table.alignment = WD_TABLE_ALIGNMENT.CENTER
    set_table_borders(mile_table)

    m_headers = ['Milestone', 'Phase / Task Description', 'Target Deliverable']
    for c_idx, h_text in enumerate(m_headers):
        cell = mile_table.rows[0].cells[c_idx]
        p = cell.paragraphs[0]
        r = p.add_run(h_text)
        r.font.bold = True
        r.font.size = Pt(9.5)
        r.font.color.rgb = RGBColor(255, 255, 255)
        set_cell_background(cell, HEX_HEADER_BG)

    milestones = [
        ('Milestone 1', 'ESP32 Firmware Adaptation & Serial Protocol', 'Working C++ code with BMP180, SG90 Servo, and Serial Parser'),
        ('Milestone 2', 'Physical Mounting & Power Integration', 'Raspberry Pi mounted on F450 with UBEC power, camera & latch secured'),
        ('Milestone 3', 'ROS 2 Humble Workspace Development', 'Complete drone_autonomous_ros package with bridge, teleop, & mission nodes'),
        ('Milestone 4', 'Bench Safety Testing (Props OFF)', 'Verification of telemetry streaming, joystick override, and servo latch on bench'),
        ('Milestone 5', 'Tethered Autonomous Takeoff Validation', 'Altitude hold and smooth takeoff verified on safety tether'),
        ('Milestone 6', 'Final Demonstration & Portal Submission', 'Untethered flight: Autonomous takeoff, payload drop, precision land, and report')
    ]

    for r_idx, row_data in enumerate(milestones, start=1):
        row = mile_table.rows[r_idx]
        bg_color = HEX_ZEBRA if r_idx % 2 == 1 else 'FFFFFF'
        for c_idx, val in enumerate(row_data):
            cell = row.cells[c_idx]
            p = cell.paragraphs[0]
            r = p.add_run(val)
            r.font.size = Pt(8.5)
            r.font.color.rgb = COLOR_SECONDARY
            set_cell_background(cell, bg_color)

    # Save document
    doc.save(output_path)
    print(f'SUCCESS: Document successfully created at: {output_path}')

if __name__ == '__main__':
    create_proposal_docx(r'c:\Users\PMYLS\Desktop\Projects\ROS Project\PROJECT_PROPOSAL.docx')
