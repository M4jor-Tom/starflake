Feature: Strafing
  Strafe along the ship's own axes without turning. Strafing and forward or
  reverse thrust share the ship blueprint's acceleration and speed limits.

  Background:
    Given a pilot ship at rest whose ship blueprint has an acceleration of 20 metres per second squared

  Scenario: Strafe left
    When the player holds "strafe_left" for 1 second
    Then the ship moves left at 20 metres per second without turning

  Scenario: Strafe right
    When the player holds "strafe_right" for 1 second
    Then the ship moves right at 20 metres per second without turning

  Scenario: Strafe up
    When the player holds "strafe_up" for 1 second
    Then the ship moves up at 20 metres per second without turning

  Scenario: Strafe down
    When the player holds "strafe_down" for 1 second
    Then the ship moves down at 20 metres per second without turning

  Scenario: Strafing while accelerating does not give a speed boost
    When the player holds "thrust" and "strafe_right" together
    Then the ship moves at 20 metres per second
