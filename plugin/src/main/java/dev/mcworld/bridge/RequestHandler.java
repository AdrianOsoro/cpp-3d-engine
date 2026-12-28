package dev.mcworld.bridge;

@FunctionalInterface
interface RequestHandler {
    /** Called on the socket thread, after HELLO has succeeded. */
    void handle(Request request);
}
