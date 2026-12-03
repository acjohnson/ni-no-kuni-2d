import React from 'react';
import { Flame, Heart, Shield, Sparkles, Sword, Zap } from 'lucide-react';
import { BattlePhase, FamiliarSlot, LockKind, PartyMemberState } from '../core/types';

interface BattleHudOverlayProps {
  party: PartyMemberState[];
  activeSlot: FamiliarSlot;
  heroLevel: number;
  potions: number;
  spiritGauge: number;
  phase: BattlePhase;
  selectedCommand: number;
  timedRingActive: boolean;
  timedRingKind: 'OFFENSE' | 'PARRY' | 'SERENADE';
  enemies: {
    id: string;
    name: string;
    hp: number;
    maxHp: number;
    alive: boolean;
    isBoss: boolean;
    staggered: boolean;
    tameLevel: number;
    charmed: boolean;
    charmTurns: number;
    locks: LockKind[];
    brokenLocks: boolean[];
  }[];
  selectedEnemy: number;
  onCommand: (cmdIdx: number) => void;
  onSwapFamiliar: (slot: FamiliarSlot) => void;
  onSelectEnemy: (idx: number) => void;
  onTimedTap: () => void;
}

export const BattleHudOverlay: React.FC<BattleHudOverlayProps> = ({
  party,
  activeSlot,
  heroLevel,
  potions,
  spiritGauge,
  phase,
  selectedCommand,
  timedRingActive,
  timedRingKind,
  enemies,
  selectedEnemy,
  onCommand,
  onSwapFamiliar,
  onSelectEnemy,
  onTimedTap,
}) => {
  const active = party[activeSlot] ?? party[0];
  const isCommandReady = phase === 'COMMAND';
  const targetEnemy = enemies[selectedEnemy];
  const canSerenade = Boolean(targetEnemy && targetEnemy.alive && targetEnemy.charmed);
  const canHeartburst = !canSerenade && spiritGauge >= 100;
  const compactParty = party.length > 3;

  const commands: {
    label: string;
    sub: string;
    icon: React.ComponentType<{ className?: string }>;
    disabled: boolean;
    serenade?: boolean;
    heartburst?: boolean;
  }[] = [
    {
      label: active.basicName,
      sub: `${active.basicKind} · Timed x2`,
      icon: Sword,
      disabled: false,
    },
    {
      label: active.skillName,
      sub: `${active.skillCost} MP · ${active.skillKind === 'HEAL' ? 'Heal+Timed' : active.skillIsAoe ? `All ${active.skillKind}` : active.skillKind}`,
      icon: active.skillKind === 'SUN' ? Flame : Sparkles,
      disabled: active.mp < active.skillCost,
    },
    {
      label: active.skill2Name,
      sub: `${active.skill2Cost} MP · ${active.skill2Kind === 'HEAL' ? 'Heal+Timed' : active.skill2IsAoe ? `All ${active.skill2Kind}` : active.skill2Kind}`,
      icon: active.skill2Kind === 'SUN' ? Flame : active.skill2Kind === 'SWORD' ? Sword : Sparkles,
      disabled: active.mp < active.skill2Cost,
    },
    {
      label: 'Guard Focus',
      sub: 'Reduce DMG · +6 MP',
      icon: Shield,
      disabled: false,
    },
    {
      label: `Star Tonic (${potions})`,
      sub: 'Party +45 HP / +10 MP',
      icon: Zap,
      disabled: potions <= 0,
    },
  ];

  if (canSerenade) {
    commands.push({
      label: 'Serenade!',
      sub: 'Tame Smitten Foe!',
      icon: Heart,
      disabled: false,
      serenade: true,
    });
  } else if (canHeartburst) {
    commands.push({
      label: 'Heartburst!',
      sub: 'LIMIT · All + 2 Locks',
      icon: Sparkles,
      disabled: false,
      heartburst: true,
    });
  }

  return (
    <div className="w-full shrink-0 border-t-2 border-[#7C623B] bg-[#141620] px-4 py-2 text-[#ECE4D4]">
      <div className="grid grid-cols-1 gap-2.5 lg:grid-cols-12">
        {/* Familiar Hot-Swap Strip (Ni No Kuni L/R instant swap, supports up to 6 familiars!) */}
        <div className="lg:col-span-5">
          <div className="mb-1 flex items-center justify-between font-pixel text-[11px] text-[#A89E8A]">
            <span>
              Party ({party.length}) · <span className="text-[#F3C86A]">Lv.{heroLevel}</span>
            </span>
            <span className="text-[#8AC4E2]">[Q/E] or Click Swap</span>
          </div>
          <div className="grid grid-cols-3 gap-1.5">
            {party.map((member) => {
              const isActive = member.slot === activeSlot;
              const hpPct = Math.round((member.hp / Math.max(1, member.maxHp)) * 100);
              const mpPct = Math.round((member.mp / Math.max(1, member.maxMp)) * 100);
              return (
                <button
                  key={member.id}
                  type="button"
                  disabled={!isCommandReady || member.hp <= 0}
                  onClick={() => onSwapFamiliar(member.slot)}
                  className={`flex flex-col text-left font-pixel transition-colors ${
                    compactParty ? 'px-1.5 py-1' : 'px-2 py-1.5'
                  } ${
                    isActive
                      ? 'rpg-slot-active'
                      : 'rpg-slot hover:border-[#8D7144]'
                  } disabled:opacity-60`}
                >
                  <div className="flex items-baseline justify-between gap-1">
                    <span className="truncate text-[10px] font-bold text-[#F6EFDF]">
                      {isActive ? '>' : ''}
                      {member.name}
                    </span>
                    <span className="text-[8px] text-[#E6B85C]">
                      {isActive ? 'OUT' : member.sign}
                    </span>
                  </div>
                  <div className={`${compactParty ? 'mt-0.5 space-y-0.5' : 'mt-1 space-y-1'} text-[8px] tabular-nums`}>
                    <div className="flex justify-between text-[#C8D4B8]">
                      <span>HP</span>
                      <span>
                        {member.hp}/{member.maxHp}
                      </span>
                    </div>
                    <div className="h-1 w-full bg-[#0C0E14] p-[0.5px]">
                      <div
                        className="h-full bg-[#68B66B] transition-all"
                        style={{ width: `${hpPct}%` }}
                      />
                    </div>
                    <div className="flex justify-between text-[#98C8E6]">
                      <span>MP</span>
                      <span>
                        {member.mp}/{member.maxMp}
                      </span>
                    </div>
                    <div className="h-1 w-full bg-[#0C0E14] p-[0.5px]">
                      <div
                        className="h-full bg-[#52A8DC] transition-all"
                        style={{ width: `${mpPct}%` }}
                      />
                    </div>
                  </div>
                </button>
              );
            })}
          </div>
        </div>

        {/* 5-6 Tactile Battle Commands (overlays Timed Strike/Parry/Serenade prompt in-place with zero height shift) */}
        <div className="relative lg:col-span-5">
          <div className="mb-1 flex items-center justify-between gap-2 font-pixel text-[11px] text-[#A89E8A]">
            <span className="truncate">
              Command · <span className="text-[#F3C86A]">{active.name}</span>
            </span>
            <div className="flex items-center gap-1.5 shrink-0" title={`Spirit Limit Gauge: ${spiritGauge}%`}>
              <span
                className={`text-[9px] font-bold tracking-wide ${
                  spiritGauge >= 100 ? 'animate-pulse text-[#FFE37A]' : 'text-[#C8B88A]'
                }`}
              >
                {spiritGauge >= 100 ? 'LIMIT!' : 'SPIRIT'}
              </span>
              <div className="flex items-center gap-0.5">
                {[0, 1, 2].map((pip) => {
                  const start = pip * 33;
                  const span = pip === 2 ? 34 : 33;
                  const fill = Math.max(0, Math.min(100, Math.round(((spiritGauge - start) / span) * 100)));
                  return (
                    <div
                      key={pip}
                      className={`h-2 w-5 border bg-[#0C0E14] p-[0.5px] ${
                        spiritGauge >= 100 ? 'border-[#FFE37A]' : 'border-[#6E5A36]'
                      }`}
                    >
                      <div
                        className={`h-full transition-all ${
                          spiritGauge >= 100 ? 'bg-[#FFE37A]' : fill >= 100 ? 'bg-[#F5B841]' : 'bg-[#C48A28]'
                        }`}
                        style={{ width: `${fill}%` }}
                      />
                    </div>
                  );
                })}
              </div>
            </div>
          </div>
          <div className="grid grid-cols-3 gap-1.5">
            {commands.map((cmd, idx) => {
              const Icon = cmd.icon;
              const isSelected = isCommandReady && selectedCommand === idx;
              return (
                <button
                  key={cmd.label}
                  type="button"
                  disabled={!isCommandReady || cmd.disabled}
                  onClick={() => onCommand(idx)}
                  className={`flex items-center gap-1.5 px-2 py-1.5 text-left font-pixel transition-colors ${
                    cmd.serenade
                      ? isSelected
                        ? 'rpg-slot-active !border-[#FF6B9D] !bg-[#3A192D] text-[#FFE4EE]'
                        : 'rpg-slot !border-[#D45082] !bg-[#2A1424] text-[#FFB8D2] hover:!border-[#FF8CB6]'
                      : cmd.heartburst
                        ? isSelected
                          ? 'rpg-slot-active !border-[#FFE37A] !bg-[#4A3614] text-[#FFF8DC]'
                          : 'rpg-slot !border-[#E6B85C] !bg-[#33240E] text-[#FFE37A] hover:!border-[#FFF0A8]'
                        : isSelected
                          ? 'rpg-slot-active text-[#FFF6DC]'
                          : 'rpg-slot text-[#D6CEBC] hover:border-[#8D7144]'
                  } disabled:cursor-not-allowed disabled:opacity-45`}
                >
                  <Icon
                    className={`h-3.5 w-3.5 shrink-0 ${
                      cmd.serenade
                        ? 'text-[#FF6B9D]'
                        : cmd.heartburst
                          ? 'text-[#FFE37A]'
                          : isSelected
                            ? 'text-[#F3C86A]'
                            : 'text-[#8C8474]'
                    }`}
                  />
                  <div className="min-w-0">
                    <div className="truncate text-[10px] font-bold">{cmd.label}</div>
                    <div className="truncate text-[8px] text-[#9E9584]">{cmd.sub}</div>
                  </div>
                </button>
              );
            })}
          </div>

          {timedRingActive && (
            <div
              className={`rpg-window absolute inset-0 z-10 flex items-center justify-between gap-3 px-3.5 py-2 font-pixel ${
                timedRingKind === 'SERENADE'
                  ? '!border-[#FF6B9D]'
                  : timedRingKind === 'OFFENSE'
                    ? '!border-[#E6B85C]'
                    : '!border-[#6CC8E8]'
              }`}
            >
              <div className="min-w-0">
                <div
                  className={`text-xs font-bold tracking-wide ${
                    timedRingKind === 'SERENADE'
                      ? 'text-[#FF8CB6]'
                      : timedRingKind === 'OFFENSE'
                        ? 'text-[#F5C864]'
                        : 'text-[#6CC8E8]'
                  }`}
                >
                  {timedRingKind === 'SERENADE'
                    ? 'Heart Sync Window!'
                    : timedRingKind === 'OFFENSE'
                      ? 'Timed Strike Window!'
                      : 'Incoming Attack — Parry!'}
                </div>
                <p className="mt-1 text-[11px] leading-snug text-[#F6EBD0]">
                  {timedRingKind === 'SERENADE'
                    ? 'Tap [Space] or click in rhythm to tame this familiar!'
                    : timedRingKind === 'OFFENSE'
                      ? 'Tap [Space] or click as the ring closes!'
                      : 'Tap [Space] or click on impact (-55% DMG)!'}
                </p>
              </div>
              <button
                type="button"
                onClick={onTimedTap}
                className={`shrink-0 border-2 px-3 py-1.5 text-xs font-bold text-[#14121A] whitespace-nowrap transition-colors ${
                  timedRingKind === 'SERENADE'
                    ? 'border-[#FFD4E5] bg-[#FF6B9D] hover:bg-[#FF8AB2]'
                    : timedRingKind === 'OFFENSE'
                      ? 'border-[#FFF0B8] bg-[#DDA03A] hover:bg-[#F0B64E]'
                      : 'border-[#D4F6FF] bg-[#5CC8EA] hover:bg-[#7CE0FC]'
                }`}
              >
                {timedRingKind === 'SERENADE'
                  ? 'Sync!'
                  : timedRingKind === 'OFFENSE'
                    ? 'Strike!'
                    : 'Parry!'}
              </button>
            </div>
          )}
        </div>

        {/* Target Enemy & Spell Lock / Tame Status */}
        <div className="lg:col-span-2">
          <div className="mb-1 font-pixel text-[11px] text-[#A89E8A]">Targets &amp; Tame</div>
          <div className="space-y-1.5">
            {enemies.map((e, idx) => {
              const isTarget = e.alive && idx === selectedEnemy;
              const canTameAtLevel = !e.isBoss && heroLevel >= e.tameLevel;
              return (
                <button
                  key={e.id}
                  type="button"
                  disabled={!isCommandReady || !e.alive}
                  onClick={() => onSelectEnemy(idx)}
                  className={`w-full px-2 py-1.5 text-left font-pixel transition-colors ${
                    !e.alive
                      ? 'rpg-slot opacity-40'
                      : e.charmed
                        ? isTarget
                          ? 'rpg-slot-active !border-[#FF6B9D] !bg-[#341628]'
                          : 'rpg-slot !border-[#C74A7A] !bg-[#261220]'
                        : isTarget
                          ? 'rpg-slot-active !border-[#D95C5C]'
                          : 'rpg-slot hover:border-[#8D7144]'
                  }`}
                >
                  <div className="flex items-center justify-between text-[11px] font-bold">
                    <span className="truncate text-[#F6EFDF]">{e.name}</span>
                    <span className={`tabular-nums ${e.charmed ? 'text-[#FF8CB6]' : 'text-[#E88A8A]'}`}>
                      {e.hp}/{e.maxHp}
                    </span>
                  </div>
                  <div className="mt-0.5 text-[9px] text-[#A89E8A]">
                    {!e.alive ? (
                      'Defeated'
                    ) : e.charmed ? (
                      <span className="font-bold text-[#FF8CB6]">SMITTEN! Use Serenade</span>
                    ) : e.staggered ? (
                      <span className="text-[#F5C45A]">Staggered!</span>
                    ) : e.locks.length > 0 ? (
                      e.locks.map((lk, li) => (e.brokenLocks[li] ? '-' : lk)).join(' ')
                    ) : e.isBoss ? (
                      'Boss'
                    ) : (
                      <span className={canTameAtLevel ? 'text-[#9CD492]' : 'text-[#8C8474]'}>
                        Tame Lv.{e.tameLevel} {canTameAtLevel ? '(OK)' : ''}
                      </span>
                    )}
                  </div>
                </button>
              );
            })}
          </div>
        </div>
      </div>
    </div>
  );
};
