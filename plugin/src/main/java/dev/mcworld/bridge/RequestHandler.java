package dev.mcworld.bridge;

/** Receives everything a client sends after HELLO. Both methods are called on the socket thread. */
interface RequestHandler {
    void handle(Request request);

    /** The client has gone; no more requests will come from it. */
    void disconnected();
}
