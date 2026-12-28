package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.IOException;
import java.net.InetAddress;
import java.net.NetworkInterface;
import java.net.Socket;
import java.nio.BufferUnderflowException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Random;
import java.util.function.Consumer;
import java.util.logging.Handler;
import java.util.logging.Level;
import java.util.logging.LogRecord;
import java.util.logging.Logger;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.Timeout;

/** Random, damaged and cut-off bytes into everything a client can reach. The seeds are fixed, so a failure repeats. */
@Timeout(30)
class FuzzTest {
    private static final long NANOS_FOR_EACH = 300_000_000;
    private static final int LEAST_ROUNDS = 500;

    private static void damage(byte[] bytes, Random random) {
        for (int changes = 1 + random.nextInt(4); changes > 0 && bytes.length > 0; changes--) {
            int at = random.nextInt(bytes.length);
            bytes[at] = switch (random.nextInt(3)) {
                case 0 -> (byte) random.nextInt();
                case 1 -> (byte) 0xff;
                default -> 0;
            };
        }
    }

    private static void string(ByteBuffer out, String text) {
        byte[] bytes = text.getBytes(StandardCharsets.UTF_8);
        out.putShort((short) bytes.length).put(bytes);
    }

    private static void survives(long seed, Consumer<ByteBuffer> reader, Consumer<ByteBuffer> proper) {
        ByteBuffer whole = ByteBuffer.allocate(4096);
        proper.accept(whole);
        byte[] good = java.util.Arrays.copyOf(whole.array(), whole.position());
        reader.accept(ByteBuffer.wrap(good));
        Random random = new Random(seed);
        long end = System.nanoTime() + NANOS_FOR_EACH;
        for (int round = 0; round < LEAST_ROUNDS || System.nanoTime() < end; round++) {
            byte[] bytes = good.clone();
            if (random.nextInt(4) == 0) {
                bytes = new byte[random.nextInt(200)];
                random.nextBytes(bytes);
            }
            damage(bytes, random);
            int length = random.nextInt(3) == 0 ? random.nextInt(bytes.length + 1) : bytes.length;
            try {
                reader.accept(ByteBuffer.wrap(bytes, 0, length));
            } catch (BufferUnderflowException | Protocol.MalformedPayload expected) {
                // Everything else would drop the client, or stop the server.
            }
        }
    }

    @Test
    void readersOnlyFailInTheTwoWaysThatAreAnswered() {
        survives(1, Protocol::readRuns, out -> out.putShort((short) 4000).putShort((short) 1).putShort((short) 96).putShort((short) 2));
        survives(2, LifeMessages::readModel, out -> {
            out.putShort((short) 7).put((byte) 2);
            for (int i = 0; i < 2; i++) {
                string(out, "minecraft:stone");
                for (float value : new float[] {0, 0, 0, 1, 1, 1, 0, 0, 0, 1}) {
                    out.putFloat(value);
                }
            }
        });
        survives(3, LifeMessages::readNewModels, out -> {
            out.putShort((short) 2);
            for (int i = 0; i < 2; i++) {
                out.putInt(i).putShort((short) 1).putDouble(1).putDouble(70).putDouble(3).putFloat(0).putFloat(0);
            }
        });
        survives(4, LifeMessages::readMoves, out -> out.put((byte) 3).putShort((short) 1).putInt(5).putDouble(1).putDouble(70)
                .putDouble(3).putFloat(0).putFloat(0));
        survives(5, LifeMessages::readNewMobs, out -> {
            out.putShort((short) 1).putInt(5);
            string(out, "minecraft:cow");
            out.put((byte) 1);
            string(out, "variant=cold;scale=0.8");
            out.putDouble(1).putDouble(2).putDouble(3).putFloat(45);
        });
        survives(6, LifeMessages::readWalks, out -> out.putShort((short) 1).putInt(1).putDouble(0).putDouble(0).putDouble(0).putFloat(1));
        survives(7, LifeMessages::readIds, out -> out.putShort((short) 2).putInt(1).putInt(2));
        survives(8, LifeMessages::readGroundQuestions, out -> out.put((byte) 6).putShort((short) 1).putInt(1).putInt(70).putInt(-3));
    }

    /** Keeps what the server says, so that the test can ask whether anything went wrong inside. */
    private static final class Said extends Handler {
        final List<String> severe = new ArrayList<>();

        @Override
        public synchronized void publish(LogRecord entry) {
            if (entry.getLevel().intValue() >= Level.SEVERE.intValue()) {
                severe.add(entry.getMessage() + " " + entry.getThrown());
            }
        }

        @Override
        public void flush() {}

        @Override
        public void close() {}
    }

    @Test
    void theServerOutlivesAnyClient() throws IOException {
        Said said = new Said();
        Logger log = Logger.getAnonymousLogger();
        log.setUseParentHandlers(false);
        log.addHandler(said);
        WorldBuilder builder = new WorldBuilder(null, null, null, 1, new Pace(1, 35));  // decodes everything, and is never ticked
        try (BridgeServer server = new BridgeServer(0, 1024, builder, log)) {
            server.start();
            Random random = new Random(9);
            long end = System.nanoTime() + 5 * NANOS_FOR_EACH;
            for (int round = 0; round < 60 || System.nanoTime() < end; round++) {
                try (Client client = random.nextInt(4) == 0 ? new Client(server.port()) : Client.greeted(server.port())) {
                    for (int frames = random.nextInt(12); frames > 0; frames--) {
                        byte[] body = new byte[random.nextInt(60)];
                        random.nextBytes(body);
                        client.send(random.nextInt(0x18), random.nextInt(), out -> out.put(body));
                    }
                    if (random.nextInt(3) == 0) {
                        byte[] noise = new byte[random.nextInt(3000)];
                        random.nextBytes(noise);
                        client.out.write(noise);
                    }
                    if (random.nextBoolean()) {
                        client.socket.setSoLinger(true, 0);  // leaves with a reset
                    }
                } catch (IOException refused) {
                    // The server may close on us at any point.
                }
            }
            Client.greeted(server.port()).close();
        }
        assertEquals(List.of(), said.severe);
    }

    @Test
    void onlyThisComputerCanConnect() throws IOException {
        try (BridgeServer server = new BridgeServer(0, 8, new WorldBuilder(null, null, null, 1, new Pace(1, 35)), Logger.getAnonymousLogger())) {
            server.start();
            new Client(server.port()).close();
            for (NetworkInterface each : NetworkInterface.networkInterfaces().toList()) {
                for (InetAddress address : each.inetAddresses().toList()) {
                    if (address.getHostAddress().equals("127.0.0.1")) {
                        continue;
                    }
                    boolean connected = true;
                    try {
                        new Socket(address, server.port()).close();
                    } catch (IOException refused) {
                        connected = false;
                    }
                    assertTrue(!connected, "reachable at " + address);
                }
            }
        }
    }
}
