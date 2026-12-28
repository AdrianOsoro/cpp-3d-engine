package dev.mcworld.bridge;

/** A reason to refuse a request, turned into an ERROR reply. */
final class Refusal extends RuntimeException {
    private static final long serialVersionUID = 1L;
    final int code;

    Refusal(int code, String message) {
        super(message);
        this.code = code;
    }
}
