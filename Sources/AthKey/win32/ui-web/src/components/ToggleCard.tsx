import { useId, type ReactNode } from "react";

interface SettingCardProps {
  icon?: ReactNode;
  title: string;
  description?: string;
  badge?: string;
  disabled?: boolean;
  labelFor?: string;
  titleId?: string;
  descriptionId?: string;
  children: ReactNode;
}

export function SettingCard({
  icon,
  title,
  description,
  badge,
  disabled = false,
  labelFor,
  titleId,
  descriptionId,
  children
}: SettingCardProps) {
  return (
    <div className={`setting-card ${disabled ? "is-disabled" : ""}`}>
      <div className="setting-card-info">
        {icon && (
          <div className="setting-card-icon" aria-hidden="true">
            {icon}
          </div>
        )}
        <div className="setting-card-copy">
          <div className="setting-card-title">
            {labelFor ? (
              <label id={titleId} htmlFor={labelFor}>
                {title}
              </label>
            ) : (
              <span id={titleId}>{title}</span>
            )}
            {badge && <span className="chip is-accent">{badge}</span>}
          </div>
          {description && (
            <div id={descriptionId} className="setting-card-desc">
              {description}
            </div>
          )}
        </div>
      </div>
      <div className="setting-card-control">{children}</div>
    </div>
  );
}

interface ToggleCardProps {
  icon?: ReactNode;
  title: string;
  description?: string;
  badge?: string;
  checked: boolean;
  disabled?: boolean;
  onChange: (nextValue: boolean) => void;
}

export function ToggleCard({
  icon,
  title,
  description,
  badge,
  checked,
  disabled = false,
  onChange
}: ToggleCardProps) {
  const inputId = useId();
  const titleId = useId();
  const descriptionId = useId();
  return (
    <SettingCard
      icon={icon}
      title={title}
      description={description}
      badge={badge}
      disabled={disabled}
      labelFor={inputId}
      titleId={titleId}
      descriptionId={descriptionId}
    >
      <input
        id={inputId}
        type="checkbox"
        role="switch"
        className="fluent-switch"
        checked={checked}
        disabled={disabled}
        aria-labelledby={titleId}
        aria-describedby={description ? descriptionId : undefined}
        onChange={(e) => onChange(e.target.checked)}
        {...({ switch: "" } as Record<string, string>)}
      />
    </SettingCard>
  );
}
