package org.cagnulen.qdomyoszwift;

public final class ProviderPolicyTest {
    private static void check(boolean value) {
        if (!value) throw new AssertionError();
    }

    public static void main(String[] args) {
        check(AfferFreeEndpoint.select(true, true, true, null) == AfferFreeEndpoint.EQUIPMENT);
        check(AfferFreeEndpoint.select(true, true, true, AfferFreeEndpoint.EQUIPMENT) == AfferFreeEndpoint.USB);
        check(AfferFreeEndpoint.select(true, true, true, AfferFreeEndpoint.USB) == AfferFreeEndpoint.EQUIPMENT);
        check(AfferFreeEndpoint.select(true, false, true, AfferFreeEndpoint.EQUIPMENT) == AfferFreeEndpoint.EQUIPMENT);
        check(AfferFreeEndpoint.select(false, true, true, null) == AfferFreeEndpoint.USB);
        check(AfferFreeEndpoint.select(false, false, true, null) == AfferFreeEndpoint.SHARED);
        check(AfferFreeEndpoint.select(false, false, false, AfferFreeEndpoint.SHARED) == null);
        check(AfferFreeReading.fresh(1500, 1000, 500));
        check(!AfferFreeReading.fresh(1501, 1000, 500));
        check(!AfferFreeReading.fresh(999, 1000, 500));
        check(!AfferFreeReading.timedOut(8999, 1000, 0, 8000));
        check(AfferFreeReading.timedOut(9000, 1000, 0, 8000));
        check(!AfferFreeReading.timedOut(9000, 1000, 8900, 8000));
        check(AfferFreeReading.timedOut(16900, 1000, 8900, 8000));
        check(AfferFreeReading.valid(0, 0, 0));
        check(AfferFreeReading.valid(210, 86, 31));
        check(!AfferFreeReading.valid(Double.NaN, 0, 0));
        check(!AfferFreeReading.valid(Double.POSITIVE_INFINITY, 0, 0));
        check(!AfferFreeReading.valid(210, -1, 31));
        check(!AfferFreeReading.valid(210, 86, 101));
        System.out.println("Provider policy and telemetry checks passed");
    }
}
