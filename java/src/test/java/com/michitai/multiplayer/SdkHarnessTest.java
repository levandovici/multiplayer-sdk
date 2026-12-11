package com.michitai.multiplayer;

import org.junit.Test;

import static org.junit.Assert.assertEquals;

public class SdkHarnessTest {
    @Test
    public void standaloneHarnessPasses() throws Exception {
        assertEquals(0, SdkTests.runHarness());
    }
}
