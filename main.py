from arduino.app_utils import Bridge

import csv
import math
import os
import threading
import time

from collections import deque
from datetime import datetime

from flask import (
    Flask,
    jsonify,
    request,
    send_from_directory
)
BASE = os.path.dirname(
    os.path.abspath(__file__)
)


STATIC = os.path.join(
    BASE,
    "static"
)


LOG = os.path.join(
    BASE,
    "logs",
    "stove_log.csv"
)


os.makedirs(
    os.path.dirname(LOG),
    exist_ok=True
)
lock = threading.Lock()


state = {

    "tc1": None,
    "tc1_cold_junction": None,
    "tc1_fault": 0,

    "tc2": None,
    "tc2_cold_junction": None,
    "tc2_fault": 0,

    "tc3": None,
    "tc3_cold_junction": None,
    "tc3_fault": 0,

    "tc4": None,
    "tc4_cold_junction": None,
    "tc4_fault": 0,

    "weight": None,

    "rpm": None,

    "pwm": 0,

    "mq7": None,
    "last_update": None,
    "initial_fuel": None,
    "burn_started": None,
    "event": "IDLE"
}

history = deque(
    maxlen=600
)
def number(value):

    try:

        value = float(value)


        if math.isfinite(value):

            return value


        return None

    except Exception:

        return None

def integer(value):

    try:

        return int(value)

    except Exception:

        return 0

def update_sensor_data(

    tc1,
    tc1_cold_junction,
    tc1_fault,

    tc2,
    tc2_cold_junction,
    tc2_fault,

    tc3,
    tc3_cold_junction,
    tc3_fault,

    tc4,
    tc4_cold_junction,
    tc4_fault,

    weight,
    rpm,
    pwm,
    mq7

):

    now = time.time()

    packet = {

        "tc1":
            number(tc1),

        "tc1_cold_junction":
            number(tc1_cold_junction),

        "tc1_fault":
            integer(tc1_fault),


        "tc2":
            number(tc2),

        "tc2_cold_junction":
            number(tc2_cold_junction),

        "tc2_fault":
            integer(tc2_fault),


        "tc3":
            number(tc3),

        "tc3_cold_junction":
            number(tc3_cold_junction),

        "tc3_fault":
            integer(tc3_fault),


        "tc4":
            number(tc4),

        "tc4_cold_junction":
            number(tc4_cold_junction),

        "tc4_fault":
            integer(tc4_fault),


        "weight":
            number(weight),

        "rpm":
            number(rpm),

        "pwm":
            integer(pwm),

        "mq7":
            number(mq7),


        "last_update":
            now
    }

    with lock:

        state.update(
            packet
        )

        history.append({

            "t": now,

            "tc1":
                packet["tc1"],

            "tc2":
                packet["tc2"],

            "tc3":
                packet["tc3"],

            "tc4":
                packet["tc4"],

            "weight":
                packet["weight"],

            "rpm":
                packet["rpm"],

            "pwm":
                packet["pwm"],

            "mq7":
                packet["mq7"]
        })


        initial_fuel = \
            state["initial_fuel"]


        event = \
            state["event"]

    print()
    print(
        "================================================"
    )

    print(
        "[LINUX RX] FOUR MAX31856 SENSOR PACKET"
    )

    print(
        "================================================"
    )


    print(
        f"TC1: {packet['tc1']} C | "
        f"CJ: {packet['tc1_cold_junction']} C | "
        f"FAULT: 0x{packet['tc1_fault']:02X}"
    )


    print(
        f"TC2: {packet['tc2']} C | "
        f"CJ: {packet['tc2_cold_junction']} C | "
        f"FAULT: 0x{packet['tc2_fault']:02X}"
    )


    print(
        f"TC3: {packet['tc3']} C | "
        f"CJ: {packet['tc3_cold_junction']} C | "
        f"FAULT: 0x{packet['tc3_fault']:02X}"
    )


    print(
        f"TC4: {packet['tc4']} C | "
        f"CJ: {packet['tc4_cold_junction']} C | "
        f"FAULT: 0x{packet['tc4_fault']:02X}"
    )


    print(
        f"Weight: {packet['weight']} kg"
    )


    print(
        f"Fan: {packet['rpm']} RPM | "
        f"{packet['pwm']}% PWM"
    )


    print(
        f"MQ-7: {packet['mq7']} V"
    )


    print(
        "================================================"
    )

    try:

        new_file = not os.path.exists(
            LOG
        )


        with open(
            LOG,
            "a",
            newline=""
        ) as f:

            writer = csv.writer(f)


            if new_file:

                writer.writerow([

                    "timestamp",

                    "tc1_C",
                    "tc1_cold_junction_C",
                    "tc1_fault",

                    "tc2_C",
                    "tc2_cold_junction_C",
                    "tc2_fault",

                    "tc3_C",
                    "tc3_cold_junction_C",
                    "tc3_fault",

                    "tc4_C",
                    "tc4_cold_junction_C",
                    "tc4_fault",

                    "weight_kg",

                    "rpm",

                    "pwm_pct",

                    "mq7_V",

                    "initial_fuel_kg",

                    "event"
                ])


            writer.writerow([

                datetime.now()
                .astimezone()
                .isoformat(
                    timespec="seconds"
                ),


                packet["tc1"],
                packet["tc1_cold_junction"],
                packet["tc1_fault"],


                packet["tc2"],
                packet["tc2_cold_junction"],
                packet["tc2_fault"],


                packet["tc3"],
                packet["tc3_cold_junction"],
                packet["tc3_fault"],


                packet["tc4"],
                packet["tc4_cold_junction"],
                packet["tc4_fault"],


                packet["weight"],

                packet["rpm"],

                packet["pwm"],

                packet["mq7"],

                initial_fuel,

                event
            ])


    except Exception as e:

        print(
            f"[CSV] Logging error: {e}",
            flush=True
        )

print(
    "Registering update_sensor_data...",
    flush=True
)


Bridge.provide(
    "update_sensor_data",
    update_sensor_data
)


print(
    "Registered update_sensor_data.",
    flush=True
)

app = Flask(
    __name__,
    static_folder=STATIC
)
@app.route("/")
def index():

    return send_from_directory(
        STATIC,
        "index.html"
    )


@app.route("/style.css")
def css():

    return send_from_directory(
        STATIC,
        "style.css"
    )


@app.route("/dashboard.js")
def javascript():

    return send_from_directory(
        STATIC,
        "dashboard.js"
    )


@app.route("/data")
def data():

    with lock:

        current = dict(
            state
        )

        recorded_history = list(
            history
        )

    if current["last_update"] is None:

        age = None

    else:

        age = (
            time.time()
            -
            current["last_update"]
        )


    bridge_alive = (

        age is not None

        and

        age < 3.0
    )

    if (

        current["weight"] is not None

        and

        current["initial_fuel"] is not None

    ):

        fuel_consumed = max(

            0.0,

            current["initial_fuel"]
            -
            current["weight"]
        )

    else:

        fuel_consumed = None


    fuel_rate = None


    if (

        fuel_consumed is not None

        and

        current["burn_started"] is not None

    ):

        minutes = (

            time.time()
            -
            current["burn_started"]

        ) / 60.0


        if minutes > 0.1:

            fuel_rate = (

                fuel_consumed
                /
                minutes
            )

    current.update({

        "age":
            age,

        "bridge":
            bridge_alive,

        "fuel_remaining":
            current["weight"],

        "fuel_consumed":
            fuel_consumed,

        "fuel_rate_kg_min":
            fuel_rate
    })


    return jsonify({

        "state":
            current,

        "history":
            recorded_history
    })

@app.route("/health")
def health():

    with lock:

        last_update = \
            state["last_update"]


    if last_update is None:

        age = None

        seen = False

    else:

        age = (
            time.time()
            -
            last_update
        )

        seen = True


    return jsonify({

        "server":
            True,

        "mcu_data_seen":
            seen,

        "data_age_seconds":
            age
    })

@app.route(
    "/setpwm"
)
def set_pwm():

    try:

        value = int(
            float(
                request.args.get(
                    "value",
                    0
                )
            )
        )


        value = max(
            0,
            min(
                100,
                value
            )
        )


        result = Bridge.call(
            "set_pwm",
            value,
            timeout=3
        )


        result.result()


        with lock:

            state["pwm"] = value


        return jsonify({

            "ok":
                True,

            "pwm":
                value
        })


    except Exception as e:

        return jsonify({

            "ok":
                False,

            "error":
                str(e)

        }), 503

@app.route(
    "/fuel/initial",
    methods=["POST"]
)
def set_initial_fuel():

    with lock:

        if state["weight"] is None:

            return jsonify({

                "ok":
                    False,

                "error":
                    "No load-cell reading"

            }), 400


        state["initial_fuel"] = \
            state["weight"]


        state["event"] = \
            "INITIAL FUEL SET"


    return jsonify({

        "ok":
            True
    })

@app.route(
    "/fuel/add",
    methods=["POST"]
)
def add_fuel():

    try:

        body = request.get_json(
            silent=True
        ) or {}


        value = float(
            body.get(
                "kg",
                0
            )
        )


        if value <= 0:

            raise ValueError()


    except Exception:

        return jsonify({

            "ok":
                False,

            "error":
                "Enter positive kg"

        }), 400


    with lock:

        if state["initial_fuel"] is None:

            return jsonify({

                "ok":
                    False,

                "error":
                    "Set initial fuel first"

            }), 400


        state["initial_fuel"] += \
            value


        state["event"] = (

            f"FUEL ADDED +"
            f"{value:.3f} kg"
        )


    return jsonify({

        "ok":
            True
    })

@app.route(
    "/event/<name>",
    methods=["POST"]
)
def event(name):

    labels = {

        "start":
            "BURN STARTED",

        "end":
            "BURN ENDED"
    }


    if name not in labels:

        return jsonify({

            "ok":
                False

        }), 400


    with lock:

        state["event"] = \
            labels[name]


        if name == "start":

            state["burn_started"] = \
                time.time()


        elif name == "end":

            pass


    return jsonify({

        "ok":
            True
    })

def web_server():

    print(
        "================================================",
        flush=True
    )

    print(
        "ESSENZ IGNIS DASHBOARD",
        flush=True
    )

    print(
        "Listening on 0.0.0.0:8080",
        flush=True
    )

    print(
        "================================================",
        flush=True
    )


    app.run(

        host="0.0.0.0",

        port=8080,

        debug=False,

        use_reloader=False,

        threaded=True
    )

def heartbeat():

    last_status = 0


    while True:

        time.sleep(1)


        now = time.time()


        if (
            now -
            last_status
            <
            10
        ):

            continue


        last_status = now


        with lock:

            last_update = \
                state["last_update"]


        if last_update is None:

            print(
                "[STATUS] Waiting for MCU...",
                flush=True
            )

        else:

            age = (
                now -
                last_update
            )


            print(
                f"[STATUS] MCU age "
                f"{age:.1f}s",
                flush=True
            )


def main():

    threading.Thread(

        target=web_server,

        daemon=True

    ).start()


    heartbeat()

if __name__ == "__main__":

    main()