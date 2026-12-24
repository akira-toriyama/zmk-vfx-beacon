import CoreBluetooth
import Foundation
import SpriteSenderCore

/// One connection to the Prospector Dongle's sprite receiver (zmk-vfx-beacon
/// src/ble_receiver.c, the protocol in its header): find the one to connect to
/// among those that advertise its service UUID (Discovery), read the report,
/// wait for the 15 ms interval the device asks for, BEGIN / pages with COMMIT /
/// END, read the report, disconnect. `list` prints what it hears and never
/// connects. Runs on the main queue (CoreBluetooth's delegate queue nil) under
/// dispatchMain(), and ends the process: there is one transfer a run. The
/// target compiles in Swift 5 language mode (Package.swift): CoreBluetooth's
/// delegate types are not Sendable, and every callback lands on the one queue
/// anyway.
final class Sender: NSObject {
    static let serviceUUID = CBUUID(string: "B5E1C0DE-7A3F-4C1B-9D2E-0F51A9C3E700")
    static let controlUUID = CBUUID(string: "B5E1C0DE-7A3F-4C1B-9D2E-0F51A9C3E701")
    static let dataUUID = CBUUID(string: "B5E1C0DE-7A3F-4C1B-9D2E-0F51A9C3E702")

    /// The first run waits for the user to answer macOS's Bluetooth
    /// permission dialog; the scan deadline runs from poweredOn, after it.
    static let authorizationSeconds = 600.0
    /// Twice what the slowest scan measured took to hear the one in range
    /// (Discovery.listenSeconds). Longer costs only the wait for one that is off.
    static let scanSeconds = 60.0
    /// Longer than a run listens for a second one (Discovery.listenSeconds): what
    /// `list` misses, a person takes to be absent.
    static let listSeconds = 60.0
    /// Connecting, discovering the service and the interval wait.
    static let connectSeconds = 20.0
    /// A pack takes about a tenth of a second a KB: a full room about 40 s.
    static let transferSeconds = 120.0
    /// The device asks for the interval a second after connecting and a Mac
    /// applies it within another (measured); the transfer runs at the slow
    /// interval when it never comes.
    static let intervalTries = 10
    static let intervalPollSeconds = 0.5

    enum Job {
        /// Print each Prospector Dongle heard in listSeconds.
        case list
        /// Print the device's report.
        case report
        case send(pack: Data)
    }

    private var central: CBCentralManager!
    private var discovery: Discovery
    private var found: Set<UUID> = []
    /// The device the run connects to; nil while it looks for one.
    private var peripheral: CBPeripheral?
    private var control: CBCharacteristic?
    private var data: CBCharacteristic?
    private let job: Job
    private var payload: Data? {
        if case .send(let pack) = job { pack } else { nil }
    }
    private var steps: [Transfer.Step] = []
    private var sending = false
    private var finished = false
    /// How far the run is, for the message of a disconnect.
    private var phase = "before the report was read"
    private var onWrite: (() -> Void)?
    private var onReport: ((Report) -> Void)?
    private var started = Date()
    private var beginAt = Date()
    private var deadline: DispatchWorkItem?

    /// `device` nil: the only Prospector Dongle in range.
    init(_ job: Job, device: UUID? = nil) {
        self.job = job
        discovery = Discovery(wanted: device)
        super.init()
    }

    /// The permission belongs to the process macOS holds responsible for the
    /// run, which is not always the app (package.sh's header).
    static let notAllowed = "Bluetooth is not allowed for the process macOS holds responsible for this run: the app itself when launchd runs it directly, else the shell, terminal or editor that started it (System Settings > Privacy & Security > Bluetooth)"

    /// Before the rotation moves: a denied permission must not cost a GIF a day.
    static func checkAuthorization() {
        let auth = CBCentralManager.authorization
        if auth == .denied || auth == .restricted {
            Exit.failure(notAllowed)
        }
    }

    func run() -> Never {
        Self.checkAuthorization()
        Log.line("start bytes=\(payload?.count ?? 0)")
        central = CBCentralManager(delegate: self, queue: nil)
        arm(seconds: Self.authorizationSeconds, "Bluetooth did not become available (permission dialog unanswered?)")
        dispatchMain()
    }

    private func arm(seconds: Double, _ message: @escaping @autoclosure () -> String) {
        after(seconds: seconds) { Exit.failure("timeout after \(Int(seconds)) s: \(message())") }
    }

    /// The one deadline there is: the next replaces it.
    private func after(seconds: Double, _ then: @escaping () -> Void) {
        deadline?.cancel()
        let item = DispatchWorkItem(block: then)
        deadline = item
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds, execute: item)
    }

    private func write(_ bytes: [UInt8], then: @escaping () -> Void) {
        onWrite = then
        peripheral!.writeValue(Data(bytes), for: control!, type: .withResponse)
    }

    private func read(then: @escaping (Report) -> Void) {
        onReport = then
        peripheral!.readValue(for: control!)
    }

    private func leave(code: Int32) {
        finished = true
        deadline?.cancel()
        if let peripheral {
            central.cancelPeripheralConnection(peripheral)
            // didDisconnect ends the process; a late disconnect must not hang it.
            DispatchQueue.main.asyncAfter(deadline: .now() + 2) { exit(code) }
        } else {
            exit(code)
        }
    }

    private var exitCode: Int32 = 1

    // MARK: the device

    private func connect(to peripheral: CBPeripheral) {
        arm(seconds: Self.connectSeconds, "the connection or the service discovery did not finish")
        self.peripheral = peripheral
        peripheral.delegate = self
        central.stopScan()
        central.connect(peripheral)
    }

    // MARK: the transfer

    private func connected() {
        read { r in
            guard let payload = self.payload else {
                print(r.line)
                self.exitCode = 0
                self.leave(code: 0)
                return
            }
            self.phase = "before the transfer"
            Log.line("report at connect: \(r.line)")
            guard r.isIdle else {
                Exit.failure("the device is in a transfer")
            }
            self.steps = Transfer.plan(count: payload.count,
                                       chunk: self.peripheral!.maximumWriteValueLength(for: .withoutResponse))
            self.awaitInterval(tries: Self.intervalTries)
        }
    }

    private func awaitInterval(tries: Int) {
        DispatchQueue.main.asyncAfter(deadline: .now() + Self.intervalPollSeconds) { [self] in
            read { r in
                if r.interval <= Report.fastInterval || tries <= 1 {
                    Log.line("interval \(Double(r.interval) * 1.25) ms after \(self.elapsed(self.started)) s")
                    self.begin()
                } else {
                    self.awaitInterval(tries: tries - 1)
                }
            }
        }
    }

    private func begin() {
        phase = "during the transfer"
        arm(seconds: Self.transferSeconds, "the transfer did not finish")
        beginAt = Date()
        write(Transfer.begin(length: payload!.count)) {
            Log.line("begin answered (room erased) after \(self.elapsed(self.beginAt)) s")
            self.sending = true
            self.pump()
        }
    }

    /// Runs the plan: data writes while CoreBluetooth takes them, a COMMIT as
    /// a write with response that pauses the data until it answers, and END,
    /// queued behind the last data write, answered once the device showed or
    /// refused the pack.
    private func pump() {
        guard sending, let peripheral, let data, let payload else { return }
        while let step = steps.first {
            switch step {
            case .write(let range):
                guard peripheral.canSendWriteWithoutResponse else { return }
                peripheral.writeValue(payload.subdata(in: range), for: data, type: .withoutResponse)
                steps.removeFirst()
            case .commit:
                steps.removeFirst()
                sending = false
                write(Transfer.commit) {
                    self.sending = true
                    self.pump()
                }
                return
            }
        }
        sending = false
        write(Transfer.end) {
            self.phase = "after the transfer, before its report was read"
            self.read { r in
                let seconds = self.elapsed(self.beginAt)
                Log.line("end answered: \(payload.count) bytes in \(seconds) s from begin; report: \(r.line)")
                if r.shown && r.isIdle {
                    self.exitCode = 0
                    self.leave(code: 0)
                } else {
                    Log.line("failed: the device did not show the pack")
                    self.leave(code: 1)
                }
            }
        }
    }

    private func elapsed(_ since: Date) -> String {
        String(format: "%.2f", -since.timeIntervalSinceNow)
    }
}

extension Sender: CBCentralManagerDelegate, CBPeripheralDelegate {
    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        switch central.state {
        case .poweredOn:
            // Bluetooth can reset during the scan: what was heard before is void.
            discovery = Discovery(wanted: discovery.wanted)
            if case .list = job {
                after(seconds: Self.listSeconds) {
                    if self.found.isEmpty { Exit.failure(self.discovery.notFound) }
                    Exit.ok()
                }
            } else {
                arm(seconds: Self.scanSeconds, self.discovery.notFound)
            }
            central.scanForPeripherals(withServices: [Self.serviceUUID])
        case .resetting:
            // Else the listening would end in a connect to a device this voids.
            if peripheral == nil { arm(seconds: Self.scanSeconds, "Bluetooth did not come back from a reset") }
        case .unauthorized:
            Exit.failure(Self.notAllowed)
        case .poweredOff:
            Exit.failure("Bluetooth is off")
        case .unsupported:
            Exit.failure("this Mac has no Bluetooth")
        default:
            break
        }
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                                    advertisementData: [String: Any], rssi RSSI: NSNumber) {
        guard self.peripheral == nil else { return }
        let isNew = found.insert(peripheral.identifier).inserted
        if isNew {
            Log.line("found rssi=\(RSSI) after \(elapsed(started)) s")
        }
        if case .list = job {
            if isNew {
                print("\(peripheral.identifier) rssi=\(RSSI)")
                fflush(stdout)
            }
            return
        }
        switch discovery.hear(peripheral.identifier) {
        case .scan:
            break
        case .listen:
            after(seconds: Discovery.listenSeconds) { self.connect(to: peripheral) }
        case .connect:
            connect(to: peripheral)
        case .refuse:
            Exit.failure(Discovery.several)
        }
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        Log.line("connected after \(elapsed(started)) s")
        peripheral.discoverServices([Self.serviceUUID])
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        Exit.failure("connect failed: \(error.map { "\($0)" } ?? "no error")")
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        if finished {
            exit(exitCode)
        }
        Exit.failure("disconnected \(phase): \(error.map { "\($0)" } ?? "no error")")
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard let service = peripheral.services?.first(where: { $0.uuid == Self.serviceUUID }) else {
            Exit.failure("the device has no sprite receiver service: \(error.map { "\($0)" } ?? "none advertised")")
        }
        peripheral.discoverCharacteristics([Self.controlUUID, Self.dataUUID], for: service)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        control = service.characteristics?.first { $0.uuid == Self.controlUUID }
        data = service.characteristics?.first { $0.uuid == Self.dataUUID }
        guard control != nil, data != nil else {
            Exit.failure("the sprite receiver service lacks its characteristics: \(error.map { "\($0)" } ?? "none discovered")")
        }
        connected()
    }

    func peripheralIsReady(toSendWriteWithoutResponse peripheral: CBPeripheral) {
        pump()
    }

    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        if let error {
            Exit.failure("the device rejected a control write: \(error)")
        }
        let then = onWrite
        onWrite = nil
        then?()
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        // A failed read leaves the characteristic's cached value in place:
        // yesterday's report would pass for today's.
        if let error {
            Exit.failure("the report could not be read: \(error)")
        }
        guard let value = characteristic.value, let report = Report(value) else {
            Exit.failure("no report of version \(Report.version) from the device (\(characteristic.value?.count ?? 0) bytes)")
        }
        let then = onReport
        onReport = nil
        then?(report)
    }
}
